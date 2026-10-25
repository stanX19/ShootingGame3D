#include "systems.hpp"
#include "game_context.hpp"
#include "game_utils.hpp"
#include "components/warp.hpp"
#include "components/physics.hpp"
#include "components/camera.hpp"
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
	if (toast.isValid()) {
		hud.updateToastText(toast, prompt);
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

void launchWarp(GameContext &context, entt::entity entity, const Vector3 &dest) {
	const auto& pos = context.registry.get<physics::Position>(entity);
	const Vector3 dir = Vector3Normalize(Vector3Subtract(dest, pos.value));
	context.registry.emplace<warp::Warp>(entity, warp::Warp(dest, dir));
	context.registry.remove<warp::WarpStaging>(entity);

	if (entity == context.currentPlayer) {
		context.soundManager.playImmediate(context.config, "sounds.hyperBoost");
		context.registry.emplace_or_replace<camera::CustomCameraPOV>(entity, camera::CustomCameraPOV{
			.positionOffset = {0.0f, 4.0f, -14.0f},
			.targetOffset = {0.0f, 2.0f, 10.0f},
			.fovy = 75.0f
		});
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
		if (std::abs(pos.value.z) > context.config.ARENA_SIZE) {
			continue;
		}
		const auto& body = view.get<collision::CollisionBody>(entity);
		const float aimTolerance = 80.0f;
		const float detectRadius = body.radius + aimTolerance;
		const RayCollision col = GetRayCollisionSphere(ray, pos.value, detectRadius);
		if (!col.hit) {
			continue;
		}
		const float centerDist = Vector3DotProduct(Vector3Subtract(pos.value, ray.position), ray.direction);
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
	const BoundingBox &destBounds,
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
	const BoundingBox &bounds,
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

	Vector3 candidate = Vector3Add(ray.position, Vector3Scale(ray.direction, targetDist));
	candidate.x = Clamp(candidate.x, bounds.min.x, bounds.max.x);
	candidate.y = Clamp(candidate.y, bounds.min.y, bounds.max.y);
	candidate.z = Clamp(candidate.z, bounds.min.z, bounds.max.z);
	return candidate;
}

void systems::WarpStagingSystem::update(GameContext &context, [[maybe_unused]] float dt) {
	auto view = context.registry.view<const warp::WarpStaging, physics::Position, physics::Rotation, const physics::Velocity>();
	for (auto [entity, staging, pos, rot, vel] : view.each()) {
		pos.value.x = Clamp(pos.value.x, staging.stagingBounds.min.x, staging.stagingBounds.max.x);
		pos.value.y = Clamp(pos.value.y, staging.stagingBounds.min.y, staging.stagingBounds.max.y);
		pos.value.z = Clamp(pos.value.z, staging.stagingBounds.min.z, staging.stagingBounds.max.z);

		// 1. Evaluate current ship alignment against destination bounds
		const Vector3 currentFwd = getForwardVector(rot.value);
		const auto aimCol = utils::geometry::calculateBBoxAimIntersection(pos.value, currentFwd, staging.destinationBounds);

		// 2. Constrain TargetRotation (or physical Rotation fallback)
		applyRotationConstraint(context, entity, pos.value, staging.destinationBounds, aimCol, rot);

		if (entity == context.currentPlayer) {
			updateStagingToast(context.hudManager, m_stagingToast, aimCol.isInside);
		}

		const float speed = Vector3Length(vel.value);
		if (!aimCol.isInside || speed < staging.launchSpeed) {
			continue;
		}

		if (entity == context.currentPlayer && m_stagingToast.isValid()) {
			context.hudManager.dismissToast(m_stagingToast);
			m_stagingToast.reset();
		}

		const float shipRadius = getShipRadius(context, entity);
		const Vector3 dest = systems::WarpStagingSystem::calculateWarpDropPoint(
			context, pos.value, currentFwd, staging.destinationBounds, shipRadius, staging.safeDistance, entity
		);
		launchWarp(context, entity, dest);
	}
}
