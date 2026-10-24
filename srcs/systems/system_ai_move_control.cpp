#include "systems.hpp"
#include "game_context.hpp"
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

static AlgorithmResult obstacleAvoidancePursuitAlgorithm(const AlgorithmContext &ctx) {
	const float currentSpeed = Vector3Length(ctx.velocity);
	const float effectiveSpeed = (currentSpeed > 1.0f) ? currentSpeed : ctx.maxSpeed;
	constexpr float TARGET_MARGIN = 6.0f;
	const float safeClearance = ctx.shipRadius + TARGET_MARGIN;
	const Vector3 pursuitDir = computeTargetPursuitAndFlyby(
		ctx.position,
		ctx.rotation,
		ctx.velocity,
		ctx.targetPos,
		ctx.targetVel,
		effectiveSpeed,
		safeClearance
	);

	constexpr float LOOKAHEAD_TIME = 3.5f;
	const float lookaheadDist = std::max(effectiveSpeed * LOOKAHEAD_TIME, 60.0f);
	const Vector3 moveDir = (currentSpeed > 2.0f) ? Vector3Normalize(ctx.velocity) : getForwardVector(ctx.rotation);

	float mostUrgentTime = LOOKAHEAD_TIME;
	Vector3 mostUrgentAvoidDir = Vector3Zeros;
	bool threatFound = false;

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
		if (colTime < 0.0f || colTime > LOOKAHEAD_TIME) {
			continue;
		}

		if (colTime < mostUrgentTime) {
			mostUrgentTime = colTime;
			threatFound = true;

			const Vector3 awayFromCenter = Vector3Normalize(ctx.position - obs.position);
			const Vector3 obsDir = Vector3Normalize(relPos);
			Vector3 tangent = pursuitDir - obsDir * Vector3DotProduct(pursuitDir, obsDir);
			if (Vector3Length(tangent) < 0.01f) {
				tangent = getUpVector(ctx.rotation);
			}
			mostUrgentAvoidDir = Vector3Normalize(Vector3Normalize(tangent) * 0.7f + awayFromCenter * 0.3f);
		}
	}

	if (!threatFound) {
		const Quaternion targetRotation = vector3ToRotation(pursuitDir);
		const float angleDiff = angleDifference(targetRotation, ctx.rotation);
		const float targetSpeed = ctx.maxSpeed * (0.5f + 0.5f * (180.0f - angleDiff) / 180.0f);
		return AlgorithmResult{pursuitDir, targetSpeed};
	}

	const float urgency = Clamp(1.0f - (mostUrgentTime / LOOKAHEAD_TIME), 0.0f, 1.0f);
	const float blendWeight = urgency * urgency * (3.0f - 2.0f * urgency);
	const Vector3 blendedDir = Vector3Normalize(Vector3Lerp(pursuitDir, mostUrgentAvoidDir, blendWeight));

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

} // namespace

void systems::AiMoveControl::update(GameContext &context, float dt)
{
	static std::vector<ObstacleSphere> s_obstacleCache;
	s_obstacleCache.clear();
	collectObstacles(context, s_obstacleCache);

	auto view = context.registry.view<const physics::Position, const physics::Rotation, const physics::Velocity, const spaceship::TurnSpeed, const spaceship::MoveTarget, const spaceship::AIMoveControl>();

	for (auto [entity, position, rotation, velocity, turnSpeed, target, aiControl] : view.each())
	{
		if (context.registry.any_of<warp::Warp, warp::WarpStaging>(entity)) {
			continue;
		}

		Vector3 targetPos = Vector3Zeros;
		Vector3 targetVel = Vector3Zeros;
		if (context.registry.valid(target.entity) && context.registry.all_of<physics::Position>(target.entity)) {
			targetPos = context.registry.get<physics::Position>(target.entity).value;
		}
		if (context.registry.valid(target.entity) && context.registry.all_of<physics::Velocity>(target.entity)) {
			targetVel = context.registry.get<physics::Velocity>(target.entity).value;
		}

		float maxSpeedVal = 0.0f;
		const auto *maxSpeedPtr = context.registry.try_get<spaceship::MaxSpeed>(entity);
		if (maxSpeedPtr != nullptr) {
			maxSpeedVal = maxSpeedPtr->value;
		}

		float shipRad = 1.0f;
		const auto *bodyPtr = context.registry.try_get<collision::CollisionBody>(entity);
		if (bodyPtr != nullptr) {
			shipRad = bodyPtr->radius;
		}

		const AlgorithmContext ctx{
			entity,
			target.entity,
			position.value,
			rotation.value,
			velocity.value,
			targetPos,
			targetVel,
			shipRad,
			maxSpeedVal,
			s_obstacleCache
		};

		const AlgorithmResult result = applyAlgorithm(aiControl.value, ctx);

		spaceship::TargetRotation &tRot = context.registry.get_or_emplace<spaceship::TargetRotation>(entity);
		tRot.value = vector3ToRotation(result.targetDir);

		if (maxSpeedPtr != nullptr) {
			const float speed = Vector3Length(velocity.value);
			const float newSpeed = Clamp(speed + Clamp(result.targetSpeed - speed, -20.0f * dt, 20.0f * dt), 0.0f, maxSpeedVal);
			spaceship::TargetVelocity &tVel = context.registry.get_or_emplace<spaceship::TargetVelocity>(entity);
			tVel.value = getForwardVector(rotation.value) * newSpeed;
		}
	}
}