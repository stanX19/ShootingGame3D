#include "systems/system_ai_move_control.hpp"
#include "game_context.hpp"
#include "game_utils.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/faction.hpp"
#include "components/identity.hpp"
#include "components/collision.hpp"
#include "components/combat.hpp"
#include "components/weapon.hpp"
#include "components/warp.hpp"
#include "utils/math_utils.hpp"
#include "utils/vector_rotation_utils.hpp"
#include "utils/algorithm_utils.hpp"
#include <cmath>
#include <vector>
#include <algorithm>

namespace {

struct ObstacleSphere {
	entt::entity entity = entt::null;
	Vector3 position{0.0f, 0.0f, 0.0f};
	Vector3 velocity{0.0f, 0.0f, 0.0f};
	float radius = 0.0f;
};

struct AlgorithmContext {
	entt::entity selfEntity;
	entt::entity targetEntity;
	Vector3 position;
	Quaternion rotation;
	Vector3 velocity;
	Vector3 targetPos;
	Vector3 targetVel;
	float shipRadius;
	float maxSpeed;
	const std::vector<ObstacleSphere> &obstacles;
	bool isLowHp = false;
};

struct AlgorithmResult {
	Vector3 targetDir;
	float targetSpeed;
};

struct TargetKinematics {
	Vector3 relPos{0.0f, 0.0f, 0.0f};
	Vector3 dirToTarget{0.0f, 0.0f, 0.0f};
	Vector3 relVel{0.0f, 0.0f, 0.0f};
	float distance = 0.0f;
	float closingSpeed = 0.0f;
};

static TargetKinematics computeTargetKinematics(
	const Vector3 &shipPos,
	const Vector3 &shipVel,
	const Vector3 &targetPos,
	const Vector3 &targetVel
) {
	TargetKinematics k;
	k.relPos = targetPos - shipPos;
	k.distance = Vector3Length(k.relPos);
	if (k.distance > 0.001f) {
		k.dirToTarget = k.relPos / k.distance;
	}
	k.relVel = shipVel - targetVel;
	k.closingSpeed = Vector3DotProduct(k.relVel, k.dirToTarget);
	return k;
}

static float computeTurnAlignmentFactor(
	const Vector3 &targetDir,
	const Quaternion &currentRot,
	float minFactor = 0.5f
) {
	const Quaternion targetRot = vector3ToRotation(targetDir);
	const float angleDiff = angleDifference(targetRot, currentRot);
	return minFactor + (1.0f - minFactor) * (180.0f - angleDiff) / 180.0f;
}

static Vector3 computeTargetPursuitAndFlyby(
	const Vector3 &shipPos,
	const Quaternion &shipRot,
	const Vector3 &shipVel,
	const Vector3 &targetPos,
	const Vector3 &targetVel,
	float effectiveSpeed,
	float safeClearance
) {
	const Vector3 leadDir = calculateLeadDirection(shipPos, targetPos, targetVel, effectiveSpeed);
	const TargetKinematics k = computeTargetKinematics(shipPos, shipVel, targetPos, targetVel);
	if (k.distance < 0.001f) {
		return getForwardVector(shipRot);
	}
	if (k.closingSpeed <= 1.0f) {
		return leadDir;
	}

	const float distToClearance = k.distance - safeClearance;
	const float timeToImpact = distToClearance / k.closingSpeed;
	constexpr float FLYBY_HORIZON = 2.5f;
	constexpr float MIN_HORIZON = 0.5f;
	if (timeToImpact > FLYBY_HORIZON) {
		return leadDir;
	}

	const Vector3 lateralVel = k.relVel - k.dirToTarget * k.closingSpeed;
	const Vector3 lateralDir = (Vector3Length(lateralVel) > 0.5f)
		? Vector3Normalize(lateralVel)
		: getUpVector(shipRot);

	const Vector3 flybyDir = Vector3Normalize(k.dirToTarget * 0.35f + lateralDir * 0.85f);
	const float t = Clamp(1.0f - (timeToImpact - MIN_HORIZON) / (FLYBY_HORIZON - MIN_HORIZON), 0.0f, 1.0f);
	const float blendWeight = t * t * (3.0f - 2.0f * t);

	return Vector3Normalize(Vector3Lerp(leadDir, flybyDir, blendWeight));
}

static AlgorithmResult missileMoveAlgorithm(const AlgorithmContext &ctx) {
	const float speed = Vector3Length(ctx.velocity);
	const Vector3 targetDir = calculateLeadDirection(ctx.position, ctx.targetPos, ctx.targetVel, speed);
	return AlgorithmResult{targetDir, ctx.maxSpeed};
}

static AlgorithmResult spaceshipMoveAlgorithm(const AlgorithmContext &ctx) {
	const float speed = Vector3Length(ctx.velocity);
	const float effectiveSpeed = (speed > 1.0f) ? speed : ctx.maxSpeed;
	constexpr float TARGET_MARGIN = 6.0f;
	const float safeClearance = ctx.shipRadius + TARGET_MARGIN;
	const Vector3 targetDir = computeTargetPursuitAndFlyby(
		ctx.position,
		ctx.rotation,
		ctx.velocity,
		ctx.targetPos,
		ctx.targetVel,
		effectiveSpeed,
		safeClearance
	);

	const float alignFactor = computeTurnAlignmentFactor(targetDir, ctx.rotation);
	return AlgorithmResult{targetDir, ctx.maxSpeed * alignFactor};
}

struct ObstacleThreat {
	bool found = false;
	float mostUrgentTime = 3.5f;
	Vector3 mostUrgentAvoidDir = Vector3Zeros;
};

static ObstacleThreat evaluateObstacleThreats(
	const AlgorithmContext &ctx,
	const Vector3 &pursuitDir,
	const Vector3 &moveDir,
	float lookaheadDist,
	float lookaheadTime
) {
	ObstacleThreat threat;
	threat.mostUrgentTime = lookaheadTime;
	for (const ObstacleSphere &obs : ctx.obstacles) {
		if (obs.entity == ctx.selfEntity || obs.entity == ctx.targetEntity) {
			continue;
		}

		const Vector3 relPos = obs.position - ctx.position;
		constexpr float SAFETY_MARGIN = 8.0f;
		const float safeRadius = obs.radius + ctx.shipRadius + SAFETY_MARGIN;
		const float maxDist = lookaheadDist + safeRadius;

		if (Vector3DotProduct(relPos, relPos) > maxDist * maxDist) {
			continue;
		}

		if (Vector3DotProduct(relPos, moveDir) < 0.0f && Vector3DotProduct(relPos, pursuitDir) < 0.0f) {
			continue;
		}

		const float colTime = calculateCollisionTime(ctx.position, ctx.velocity, obs.position, obs.velocity, safeRadius);
		if (colTime < 0.0f || colTime > lookaheadTime) {
			continue;
		}

		if (colTime < threat.mostUrgentTime) {
			threat.mostUrgentTime = colTime;
			threat.found = true;

			const Vector3 awayFromCenter = Vector3Normalize(ctx.position - obs.position);
			const Vector3 obsDir = Vector3Normalize(relPos);
			const Vector3 rawTangent = pursuitDir - obsDir * Vector3DotProduct(pursuitDir, obsDir);
			const Vector3 tangent = (Vector3Length(rawTangent) < 0.01f) ? getUpVector(ctx.rotation) : rawTangent;
			threat.mostUrgentAvoidDir = Vector3Normalize(Vector3Normalize(tangent) * 0.7f + awayFromCenter * 0.3f);
		}
	}
	return threat;
}

static AlgorithmResult obstacleAvoidancePursuitAlgorithm(const AlgorithmContext &ctx) {
	const float currentSpeed = Vector3Length(ctx.velocity);
	const float effectiveSpeed = (currentSpeed > 1.0f) ? currentSpeed : ctx.maxSpeed;
	constexpr float TARGET_MARGIN = 6.0f;
	const float safeClearance = ctx.shipRadius + TARGET_MARGIN;
	const Vector3 pursuitDir = computeTargetPursuitAndFlyby(
		ctx.position, ctx.rotation, ctx.velocity, ctx.targetPos, ctx.targetVel, effectiveSpeed, safeClearance
	);

	constexpr float LOOKAHEAD_TIME = 3.5f;
	const float lookaheadDist = std::max(effectiveSpeed * LOOKAHEAD_TIME, 60.0f);
	const Vector3 moveDir = (currentSpeed > 2.0f) ? Vector3Normalize(ctx.velocity) : getForwardVector(ctx.rotation);
	const ObstacleThreat threat = evaluateObstacleThreats(ctx, pursuitDir, moveDir, lookaheadDist, LOOKAHEAD_TIME);

	if (!threat.found) {
		const float align = computeTurnAlignmentFactor(pursuitDir, ctx.rotation);
		return AlgorithmResult{pursuitDir, ctx.maxSpeed * align};
	}

	const float urgency = Clamp(1.0f - (threat.mostUrgentTime / LOOKAHEAD_TIME), 0.0f, 1.0f);
	const float blendWeight = urgency * urgency * (3.0f - 2.0f * urgency);
	const Vector3 blendedDir = Vector3Normalize(Vector3Lerp(pursuitDir, threat.mostUrgentAvoidDir, blendWeight));
	const float align = computeTurnAlignmentFactor(blendedDir, ctx.rotation);
	const float avoidanceThrottle = 1.0f - 0.35f * urgency;

	return AlgorithmResult{blendedDir, ctx.maxSpeed * align * avoidanceThrottle};
}

static AlgorithmResult applyPursuitObstacleAvoidance(
	const AlgorithmContext &ctx,
	const Vector3 &desiredDir,
	float desiredSpeed,
	float effectiveSpeed,
	float currentSpeed
) {
	constexpr float LOOKAHEAD_TIME = 3.5f;
	const float lookaheadDist = std::max(effectiveSpeed * LOOKAHEAD_TIME, 60.0f);
	const Vector3 moveDir = (currentSpeed > 2.0f) ? Vector3Normalize(ctx.velocity) : getForwardVector(ctx.rotation);
	const ObstacleThreat threat = evaluateObstacleThreats(ctx, desiredDir, moveDir, lookaheadDist, LOOKAHEAD_TIME);
	if (!threat.found) {
		return AlgorithmResult{desiredDir, desiredSpeed};
	}
	const float urgency = Clamp(1.0f - (threat.mostUrgentTime / LOOKAHEAD_TIME), 0.0f, 1.0f);
	const float blendWeight = urgency * urgency * (3.0f - 2.0f * urgency);
	const Vector3 blendedDir = Vector3Normalize(Vector3Lerp(desiredDir, threat.mostUrgentAvoidDir, blendWeight));
	if (ctx.isLowHp) {
		return AlgorithmResult{blendedDir, ctx.maxSpeed};
	}
	const float avoidedSpeed = std::max(desiredSpeed * (1.0f - 0.35f * urgency), ctx.maxSpeed * 0.5f * urgency);
	return AlgorithmResult{blendedDir, Clamp(avoidedSpeed, 0.0f, ctx.maxSpeed)};
}

static AlgorithmResult pursuitAvoidanceAlgorithm(const AlgorithmContext &ctx) {
	const float currentSpeed = Vector3Length(ctx.velocity);
	const float effectiveSpeed = (currentSpeed > 1.0f) ? currentSpeed : ctx.maxSpeed;
	const TargetKinematics k = computeTargetKinematics(ctx.position, ctx.velocity, ctx.targetPos, ctx.targetVel);
	if (k.distance < 0.001f) {
		return AlgorithmResult{getForwardVector(ctx.rotation), ctx.isLowHp ? ctx.maxSpeed : 0.0f};
	}

	// 1. Stable predictive lead direction
	const float leadSpeed = (k.distance > 150.0f) ? ctx.maxSpeed : effectiveSpeed;
	const Vector3 leadDir = calculateLeadDirection(ctx.position, ctx.targetPos, ctx.targetVel, leadSpeed);

	// 2. Smooth collision flyby when on direct collision course (smooth Hermite blend)
	constexpr float SAFE_DISTANCE = 8.0f;
	const float timeToImpact = (k.closingSpeed > 2.0f)
		? ((k.distance - ctx.shipRadius - SAFE_DISTANCE) / k.closingSpeed)
		: 999.0f;
	Vector3 targetDir = leadDir;
	if (timeToImpact < 1.6f) {
		const Vector3 flybyDir = Vector3Normalize(k.dirToTarget * 0.4f + getUpVector(ctx.rotation) * 0.8f);
		const float t = Clamp(1.0f - timeToImpact / 1.6f, 0.0f, 1.0f);
		targetDir = Vector3Normalize(Vector3Lerp(leadDir, flybyDir, t * t * (3.0f - 2.0f * t)));
	}

	// 3. Continuous Firing Window Throttle (bypassed at low HP to stay at full speed)
	float finalSpeed = ctx.maxSpeed;
	if (!ctx.isLowHp) {
		const float alignment = Vector3DotProduct(getForwardVector(ctx.rotation), leadDir);
		const float windowFactor = Clamp((alignment + 0.2f) / 1.2f, 0.25f, 1.0f);
		constexpr float OPTIMAL_STANDOFF = 50.0f;
		const float targetSpeed = Vector3Length(ctx.targetVel);
		const float approachFactor = Clamp((k.distance - OPTIMAL_STANDOFF) / 100.0f, -0.5f, 1.0f);
		const float pursuitSpeed = targetSpeed + (ctx.maxSpeed - targetSpeed) * approachFactor;
		finalSpeed = Clamp(pursuitSpeed * windowFactor, 0.0f, ctx.maxSpeed);
	}

	// 4. Asteroid & hull obstacle avoidance
	return applyPursuitObstacleAvoidance(ctx, targetDir, finalSpeed, effectiveSpeed, currentSpeed);
}

static AlgorithmResult applyAlgorithm(
	spaceship::AIMoveControl::Type algoType,
	const AlgorithmContext &ctx
) {
	switch (algoType) {
		case spaceship::AIMoveControl::Type::MISSILE_SUICIDAL:
			return missileMoveAlgorithm(ctx);
		case spaceship::AIMoveControl::Type::OBSTACLE_AVOIDANCE:
			return obstacleAvoidancePursuitAlgorithm(ctx);
		case spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE:
			return pursuitAvoidanceAlgorithm(ctx);
		case spaceship::AIMoveControl::Type::SPACESHIP:
		default:
			return spaceshipMoveAlgorithm(ctx);
	}
}

static void collectObstacles(const GameContext &context, std::vector<ObstacleSphere> &outObstacles) {
	for (auto [entity, pos, body] : context.registry.view<const physics::Position, const collision::CollisionBody, const identity::tag::Asteroid>().each()) {
		const auto *velPtr = context.registry.try_get<physics::Velocity>(entity);
		const Vector3 vel = (velPtr != nullptr) ? velPtr->value : Vector3Zeros;
		outObstacles.push_back(ObstacleSphere{entity, pos.value, vel, body.radius});
	}

	for (auto [entity, pos, body] : context.registry.view<const physics::Position, const collision::CollisionBody, const identity::tag::Spaceship>().each()) {
		const auto *velPtr = context.registry.try_get<physics::Velocity>(entity);
		const Vector3 vel = (velPtr != nullptr) ? velPtr->value : Vector3Zeros;
		outObstacles.push_back(ObstacleSphere{entity, pos.value, vel, body.radius});
	}
}

static void handleAiWarpStaging(
	GameContext &context,
	entt::entity entity,
	const Vector3 &pos,
	const warp::WarpStaging &staging
) {
	const Vector3 destCenter = game_utils::randomPosInBox(
		staging.destinationBounds,
		static_cast<int>(entity)
	);
	const Vector3 toDest = destCenter - pos;
	const Vector3 aimDir = (Vector3LengthSqr(toDest) > 1e-4f) ? Vector3Normalize(toDest) : context.config.arena.battleAxis;
	auto &tRot = context.registry.get_or_emplace<spaceship::TargetRotation>(entity);
	auto &tVel = context.registry.get_or_emplace<spaceship::TargetVelocity>(entity);
	tRot.value = vector3ToRotation(aimDir);
	tVel.value = aimDir * (staging.launchSpeed * 1.5f);
}

static Vector3 getFallbackBattleArenaCenter(
	const GameContext &context,
	const Vector3 &myPos,
	faction::FacVal myFaction
) {
	const config::Arena *bestArena = nullptr;
	float bestDistSqr = 1e18f;
	for (const auto &arena : context.config.arenas) {
		if (arena.type != config::Arena::Type::BATTLE || (arena.faction & myFaction) != 0) {
			continue;
		}
		const Vector3 center = arena.bounds.getCenter();
		const float d2 = Vector3DistanceSqr(myPos, center);
		if (d2 < bestDistSqr) {
			bestDistSqr = d2;
			bestArena = &arena;
		}
	}
	if (bestArena != nullptr) {
		return bestArena->bounds.getCenter();
	}
	return context.config.arena.bounds.getCenter();
}

static std::pair<Vector3, Vector3> resolveTargetTransform(
	const GameContext &context,
	entt::entity selfEntity,
	entt::entity targetEntity,
	const Vector3 &selfPos
) {
	if (targetEntity != entt::null && context.registry.valid(targetEntity)) {
		const auto [posPtr, velPtr] = context.registry.try_get<physics::Position, physics::Velocity>(targetEntity);
		if (posPtr != nullptr) {
			const Vector3 targetVel = (velPtr != nullptr) ? velPtr->value : Vector3Zeros;
			return {posPtr->value, targetVel};
		}
	}
	const auto *facPtr = context.registry.try_get<faction::Faction>(selfEntity);
	const faction::FacVal facVal = (facPtr != nullptr) ? facPtr->value : faction::FAC_NONE;
	return {getFallbackBattleArenaCenter(context, selfPos, facVal), Vector3Zeros};
}

static void executeMissileMovement(
	GameContext &context,
	entt::entity entity,
	const spaceship::MoveTarget &target,
	const Vector3 &pos,
	const Quaternion &rot,
	const Vector3 &vel
) {
	if (target.entity == entt::null || !context.registry.valid(target.entity)) {
		return;
	}
	const auto [posPtr, velPtr] = context.registry.try_get<physics::Position, physics::Velocity>(target.entity);
	if (posPtr == nullptr) {
		return;
	}

	const Vector3 targetVel = (velPtr != nullptr) ? velPtr->value : Vector3Zeros;
	const auto *maxSpeedPtr = context.registry.try_get<spaceship::MaxSpeed>(entity);
	const float speed = Vector3Length(vel);
	const float maxSpeed = (maxSpeedPtr != nullptr) ? maxSpeedPtr->value : speed;
	const Vector3 leadDir = calculateLeadDirection(pos, posPtr->value, targetVel, speed > 1.0f ? speed : maxSpeed);

	auto &tRot = context.registry.get_or_emplace<spaceship::TargetRotation>(entity);
	tRot.value = vector3ToRotation(leadDir);
	if (maxSpeedPtr != nullptr) {
		auto &tVel = context.registry.get_or_emplace<spaceship::TargetVelocity>(entity);
		tVel.value = getForwardVector(rot) * maxSpeed;
	}
}

static void executeAiMovement(
	GameContext &context,
	entt::entity entity,
	float dt,
	const spaceship::MoveTarget &target,
	spaceship::AIMoveControl::Type algoType,
	const Vector3 &pos,
	const Quaternion &rot,
	const Vector3 &vel,
	const std::vector<ObstacleSphere> &obstacles
) {
	if (algoType == spaceship::AIMoveControl::Type::MISSILE) {
		executeMissileMovement(context, entity, target, pos, rot, vel);
		return;
	}

	const auto [targetPos, targetVel] = resolveTargetTransform(context, entity, target.entity, pos);

	const auto [maxSpeedPtr, bodyPtr, hpPtr] =
		context.registry.try_get<const spaceship::MaxSpeed, const collision::CollisionBody, const combat::HP>(entity);
	const float maxSpeed = (maxSpeedPtr != nullptr) ? maxSpeedPtr->value : 0.0f;
	const float shipRad = (bodyPtr != nullptr) ? bodyPtr->radius : 1.0f;
	constexpr float LOW_HP_THRESHOLD = 0.4f;
	const bool isLowHp = (hpPtr != nullptr && hpPtr->maxValue > 0.0f && (hpPtr->value / hpPtr->maxValue) < LOW_HP_THRESHOLD);

	const AlgorithmContext ctx{entity, target.entity, pos, rot, vel, targetPos, targetVel, shipRad, maxSpeed, obstacles, isLowHp};
	const AlgorithmResult result = applyAlgorithm(algoType, ctx);

	auto &tRot = context.registry.get_or_emplace<spaceship::TargetRotation>(entity);
	tRot.value = vector3ToRotation(result.targetDir);

	if (maxSpeedPtr != nullptr) {
		const float speed = Vector3Length(vel);
		const auto [thrusterPtr, massPtr] = context.registry.try_get<spaceship::Thruster, physics::Mass>(entity);
		const float accel = (thrusterPtr != nullptr && massPtr != nullptr && massPtr->value > 0.001f)
			? (thrusterPtr->forwardForce / massPtr->value)
			: 40.0f;
		const float maxSpeedChange = accel * dt;
		const float newSpeed = Clamp(speed + Clamp(result.targetSpeed - speed, -maxSpeedChange, maxSpeedChange), 0.0f, maxSpeed);
		auto &tVel = context.registry.get_or_emplace<spaceship::TargetVelocity>(entity);
		tVel.value = getForwardVector(rot) * newSpeed;
	}
}

} // namespace

void systems::AiMoveControl::update(GameContext &context, float dt)
{
	static std::vector<ObstacleSphere> s_obstacleCache;
	s_obstacleCache.clear();
	collectObstacles(context, s_obstacleCache);

	auto view = context.registry.view<const physics::Position, const physics::Rotation, const physics::Velocity, const spaceship::Thruster, const physics::Mass, const spaceship::MoveTarget, const spaceship::AIMoveControl>();

	for (auto [entity, position, rotation, velocity, thruster, mass, target, aiControl] : view.each())
	{
		if (context.registry.all_of<warp::Warp>(entity)) {
			continue;
		}

		const auto *staging = context.registry.try_get<warp::WarpStaging>(entity);
		if (staging != nullptr) {
			handleAiWarpStaging(context, entity, position.value, *staging);
			continue;
		}

		executeAiMovement(context, entity, dt, target, aiControl.value, position.value, rotation.value, velocity.value, s_obstacleCache);
	}
}
