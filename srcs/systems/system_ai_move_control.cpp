#include "systems.hpp"
#include "game_context.hpp"
#include "game_utils.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/identity.hpp"
#include "components/collision.hpp"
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
};

struct AlgorithmResult {
	Vector3 targetDir;
	float targetSpeed;
};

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

	const Vector3 relPos = targetPos - shipPos;
	const float dist = Vector3Length(relPos);
	if (dist < 0.001f) {
		return getForwardVector(shipRot);
	}

	const Vector3 dirToTarget = relPos / dist;
	const Vector3 relVel = shipVel - targetVel;
	const float closingSpeed = Vector3DotProduct(relVel, dirToTarget);

	if (closingSpeed <= 1.0f) {
		return leadDir;
	}

	const float distToClearance = dist - safeClearance;
	const float timeToImpact = distToClearance / closingSpeed;

	constexpr float FLYBY_HORIZON = 2.5f;
	constexpr float MIN_HORIZON = 0.5f;
	if (timeToImpact > FLYBY_HORIZON) {
		return leadDir;
	}

	const Vector3 lateralVel = relVel - dirToTarget * closingSpeed;
	Vector3 lateralDir;
	if (Vector3Length(lateralVel) > 0.5f) {
		lateralDir = Vector3Normalize(lateralVel);
	} else {
		lateralDir = getUpVector(shipRot);
	}

	const Vector3 flybyDir = Vector3Normalize(dirToTarget * 0.35f + lateralDir * 0.85f);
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

	const Quaternion targetRotation = vector3ToRotation(targetDir);
	const float angleDiff = angleDifference(targetRotation, ctx.rotation);
	const float targetSpeed = ctx.maxSpeed * (0.5f + 0.5f * (180.0f - angleDiff) / 180.0f);

	return AlgorithmResult{targetDir, targetSpeed};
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
		const Quaternion targetRotation = vector3ToRotation(pursuitDir);
		const float angleDiff = angleDifference(targetRotation, ctx.rotation);
		const float targetSpeed = ctx.maxSpeed * (0.5f + 0.5f * (180.0f - angleDiff) / 180.0f);
		return AlgorithmResult{pursuitDir, targetSpeed};
	}

	const float urgency = Clamp(1.0f - (threat.mostUrgentTime / LOOKAHEAD_TIME), 0.0f, 1.0f);
	const float blendWeight = urgency * urgency * (3.0f - 2.0f * urgency);
	const Vector3 blendedDir = Vector3Normalize(Vector3Lerp(pursuitDir, threat.mostUrgentAvoidDir, blendWeight));

	const Quaternion targetRotation = vector3ToRotation(blendedDir);
	const float angleDiff = angleDifference(targetRotation, ctx.rotation);
	const float baseSpeed = ctx.maxSpeed * (0.5f + 0.5f * (180.0f - angleDiff) / 180.0f);
	const float avoidanceThrottle = 1.0f - 0.35f * urgency;
	const float targetSpeed = baseSpeed * avoidanceThrottle;

	return AlgorithmResult{blendedDir, targetSpeed};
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
		case spaceship::AIMoveControl::Type::SPACESHIP:
		default:
			return spaceshipMoveAlgorithm(ctx);
	}
}

static void collectObstacles(const GameContext &context, std::vector<ObstacleSphere> &outObstacles) {
	for (auto [entity, pos, body] : context.registry.view<const physics::Position, const collision::CollisionBody, const identity::tag::Asteroid>().each()) {
		Vector3 vel = Vector3Zeros;
		const auto *velPtr = context.registry.try_get<physics::Velocity>(entity);
		if (velPtr != nullptr) {
			vel = velPtr->value;
		}
		outObstacles.push_back(ObstacleSphere{entity, pos.value, vel, body.radius});
	}

	for (auto [entity, pos, body] : context.registry.view<const physics::Position, const collision::CollisionBody, const identity::tag::Spaceship>().each()) {
		Vector3 vel = Vector3Zeros;
		const auto *velPtr = context.registry.try_get<physics::Velocity>(entity);
		if (velPtr != nullptr) {
			vel = velPtr->value;
		}
		outObstacles.push_back(ObstacleSphere{entity, pos.value, vel, body.radius});
	}

	for (auto [entity, pos, body] : context.registry.view<const physics::Position, const collision::CollisionBody, const weapon::tag::Missile>().each()) {
		Vector3 vel = Vector3Zeros;
		const auto *velPtr = context.registry.try_get<physics::Velocity>(entity);
		if (velPtr != nullptr) {
			vel = velPtr->value;
		}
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
		staging.destinationBounds.min,
		staging.destinationBounds.max,
		static_cast<int>(entity)
	);
	const Vector3 toDest = Vector3Subtract(destCenter, pos);
	const Vector3 aimDir = (Vector3LengthSqr(toDest) > 1e-4f) ? Vector3Normalize(toDest) : Vector3{0.0f, 0.0f, 1.0f};
	auto &tRot = context.registry.get_or_emplace<spaceship::TargetRotation>(entity);
	auto &tVel = context.registry.get_or_emplace<spaceship::TargetVelocity>(entity);
	tRot.value = vector3ToRotation(aimDir);
	tVel.value = Vector3Scale(aimDir, staging.launchSpeed * 1.5f);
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
	const auto [targetPosPtr, targetVelPtr] = context.registry.try_get<physics::Position, physics::Velocity>(target.entity);
	const Vector3 targetPos = (targetPosPtr != nullptr) ? targetPosPtr->value : Vector3Zeros;
	const Vector3 targetVel = (targetVelPtr != nullptr) ? targetVelPtr->value : Vector3Zeros;

	const auto [maxSpeedPtr, bodyPtr] = context.registry.try_get<spaceship::MaxSpeed, collision::CollisionBody>(entity);
	const float maxSpeed = (maxSpeedPtr != nullptr) ? maxSpeedPtr->value : 0.0f;
	const float shipRad = (bodyPtr != nullptr) ? bodyPtr->radius : 1.0f;

	const AlgorithmContext ctx{entity, target.entity, pos, rot, vel, targetPos, targetVel, shipRad, maxSpeed, obstacles};
	const AlgorithmResult result = applyAlgorithm(algoType, ctx);

	auto &tRot = context.registry.get_or_emplace<spaceship::TargetRotation>(entity);
	tRot.value = vector3ToRotation(result.targetDir);

	if (maxSpeedPtr != nullptr) {
		const float speed = Vector3Length(vel);
		const float newSpeed = Clamp(speed + Clamp(result.targetSpeed - speed, -20.0f * dt, 20.0f * dt), 0.0f, maxSpeed);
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

	auto view = context.registry.view<const physics::Position, const physics::Rotation, const physics::Velocity, const spaceship::TurnSpeed, const spaceship::MoveTarget, const spaceship::AIMoveControl>();

	for (auto [entity, position, rotation, velocity, turnSpeed, target, aiControl] : view.each())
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