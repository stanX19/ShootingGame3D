#include "systems/system_warp_staging.hpp"
#include "game_context.hpp"
#include "game_utils.hpp"
#include "components/warp.hpp"
#include "components/physics.hpp"
#include "components/collision.hpp"
#include "components/spaceship.hpp"
#include "utils/bbox_aim_utils.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <cmath>
#include <algorithm>
#include <string>

namespace {

float getShipRadius(const GameContext &context, entt::entity entity) {
	const auto *col = context.registry.try_get<collision::CollisionBody>(entity);
	return (col != nullptr) ? col->radius : 5.0f;
}

void updateStagingToast(HudManager &hud, ToastHandle &toast, bool aligned) {
	const std::string prompt = aligned
		? "ACCELERATE TO WARP"
		: "ALIGN SHIP WITH WARP VECTOR";
	const Color col = aligned ? SKYBLUE : ORANGE;
	if (toast.isValid() && hud.updateToastText(toast, prompt)) {
		return;
	}
	ToastConfig cfg;
	cfg.text = prompt;
	cfg.slot = ToastSlot::TOP_NOTIF;
	cfg.fontSize = 22;
	cfg.color = col;
	cfg.duration = 0.0f;
	cfg.priority = ToastPriority::HIGH;
	toast = hud.addToast(cfg);
}

void launchWarp(GameContext &context, entt::entity entity, Vector3 dest) {
	const auto [posPtr, velPtr] = context.registry.try_get<const physics::Position, const physics::Velocity>(entity);
	if (posPtr == nullptr) {
		return;
	}
	const Vector3 dir = Vector3Normalize(dest - posPtr->value);
	const float exitSpeed = (velPtr != nullptr) ? Vector3Length(velPtr->value) : 0.0f;
	context.registry.emplace_or_replace<warp::Warp>(
		entity,
		warp::Warp(dest, dir, context.config.warp.speed, 1.0f, exitSpeed)
	);
	context.registry.remove<warp::WarpStaging>(entity);

	if (entity == context.currentPlayer) {
		context.soundManager.playImmediate(context.config, "sounds.hyperBoost");
	}
}

static float findClosestObstacleStopDistance(
	const GameContext &context,
	const Ray &ray,
	float shipRadius,
	float safeDistance,
	entt::entity ignoreEntity
) {
	float closestObstacleStopDist = 1e9f;
	const auto view = context.registry.view<physics::Position, collision::CollisionBody>();
	for (const auto entity : view) {
		if (entity == ignoreEntity || context.registry.all_of<warp::WarpStaging>(entity)) {
			continue;
		}
		const auto& pos = view.get<physics::Position>(entity);
		if (!context.config.arena.bounds.contains(pos.value)) {
			continue;
		}
		const auto& body = view.get<collision::CollisionBody>(entity);
		const float aimTolerance = 80.0f;
		const float detectRadius = body.radius + aimTolerance;
		const RayCollision col = GetRayCollisionSphere(ray, pos.value, detectRadius);
		if (!col.hit) {
			continue;
		}
		const float centerDist = Vector3DotProduct(pos.value - ray.position, ray.direction);
		if (centerDist <= shipRadius) {
			continue;
		}
		const float stopDist = centerDist - body.radius - shipRadius - safeDistance;
		if (stopDist < closestObstacleStopDist) {
			closestObstacleStopDist = stopDist;
		}
	}
	return closestObstacleStopDist;
}

static void applyRotationConstraint(
	GameContext &context,
	entt::entity entity,
	const Vector3 &pos,
	const geometry::BBox &destBounds,
	const utils::geometry::BBoxAimIntersection &aimCol,
	physics::Rotation &rot
) {
	auto *tRot = context.registry.try_get<spaceship::TargetRotation>(entity);
	if (tRot != nullptr) {
		const Vector3 targetFwd = getForwardVector(tRot->value);
		const auto targetCol = utils::geometry::calculateBBoxAimIntersection(pos, targetFwd, destBounds);
		if (!targetCol.isInside) {
			tRot->value = vector3ToRotation(targetCol.clampedDirection, tRot->value);
		}
		return;
	}
	if (!aimCol.isInside) {
		rot.value = vector3ToRotation(aimCol.clampedDirection, rot.value);
	}
}

} // namespace

Vector3 systems::WarpStagingSystem::calculateWarpDropPoint(
	const GameContext &context,
	Vector3 origin,
	Vector3 direction,
	const geometry::BBox &bounds,
	float shipRadius,
	float safeDistance,
	entt::entity ignoreEntity
) {
	const Ray ray{origin, Vector3Normalize(direction)};
	const float obstacleStopDist = findClosestObstacleStopDistance(context, ray, shipRadius, safeDistance, ignoreEntity);
	const bool hitObstacle = (obstacleStopDist < 1e8f);

	// Default destination is the rear wall furthest from the map center
	const float rearZ = (std::abs(bounds.min.z) > std::abs(bounds.max.z)) ? bounds.min.z : bounds.max.z;
	const float planeDist = (std::abs(ray.direction.z) > 1e-4f)
		? ((rearZ - ray.position.z) / ray.direction.z)
		: 500.0f;

	float targetDist = std::max(50.0f, planeDist);
	if (hitObstacle) {
		targetDist = std::max(50.0f, obstacleStopDist);
	}

	Vector3 candidate = ray.position + (ray.direction * targetDist);
	candidate = bounds.clamp(candidate);
	return candidate;
}

void systems::WarpStagingSystem::update(GameContext &context, [[maybe_unused]] float dt) {
	auto view = context.registry.view<const warp::WarpStaging, physics::Position, physics::Rotation, const physics::Velocity>();
	bool playerStagingActive = false;
	for (auto [entity, staging, pos, rot, vel] : view.each()) {
		// 1. Evaluate current ship alignment against destination bounds
		const Vector3 currentFwd = getForwardVector(rot.value);
		const auto aimCol = utils::geometry::calculateBBoxAimIntersection(pos.value, currentFwd, staging.destinationBounds);

		// 2. Constrain TargetRotation (or physical Rotation fallback)
		applyRotationConstraint(context, entity, pos.value, staging.destinationBounds, aimCol, rot);

		const bool showPlayerToast = (entity == context.currentPlayer)
			&& context.registry.all_of<spaceship::tag::PlayerControlledMove>(entity);

		const bool readyToLaunch = aimCol.isInside && Vector3Length(vel.value) >= staging.launchSpeed;
		if (!readyToLaunch && showPlayerToast) {
			updateStagingToast(context.hudManager, m_stagingToast, aimCol.isInside);
			playerStagingActive = true;
		}
		if (!readyToLaunch) {
			continue;
		}

		const float shipRadius = getShipRadius(context, entity);
		const Vector3 dest = systems::WarpStagingSystem::calculateWarpDropPoint(
			context, pos.value, currentFwd, staging.destinationBounds, shipRadius, staging.safeDistance, entity
		);
		launchWarp(context, entity, dest);
	}

	if (!playerStagingActive && m_stagingToast.isValid()) {
		context.hudManager.dismissToast(m_stagingToast);
		m_stagingToast.reset();
	}
}
