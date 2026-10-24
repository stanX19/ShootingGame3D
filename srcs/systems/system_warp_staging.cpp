#include "systems.hpp"
#include "game_context.hpp"
#include "game_utils.hpp"
#include "components/warp.hpp"
#include "components/physics.hpp"
#include "components/camera.hpp"
#include "components/collision.hpp"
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

void processPlayerStaging(
	GameContext &context, entt::entity entity, const warp::WarpStaging &staging,
	physics::Position &pos, const physics::Rotation &rot, const physics::Velocity &vel, ToastHandle &toast
) {
	pos.value.x = Clamp(pos.value.x, staging.stagingBounds.min.x, staging.stagingBounds.max.x);
	pos.value.y = Clamp(pos.value.y, staging.stagingBounds.min.y, staging.stagingBounds.max.y);
	pos.value.z = Clamp(pos.value.z, staging.stagingBounds.min.z, staging.stagingBounds.max.z);

	const bool insideDest = (pos.value.x >= staging.destinationBounds.min.x && pos.value.x <= staging.destinationBounds.max.x &&
	                         pos.value.y >= staging.destinationBounds.min.y && pos.value.y <= staging.destinationBounds.max.y &&
	                         pos.value.z >= staging.destinationBounds.min.z && pos.value.z <= staging.destinationBounds.max.z);
	const Vector3 fwd = getForwardVector(rot.value);
	const Ray ray{pos.value, fwd};
	const RayCollision boxCol = GetRayCollisionBox(ray, staging.destinationBounds);
	const bool aligned = insideDest || boxCol.hit;
	updateStagingToast(context.hudManager, toast, aligned);

	const float speed = Vector3Length(vel.value);
	if (!aligned || speed < staging.launchSpeed) {
		return;
	}

	if (toast.isValid()) {
		context.hudManager.dismissToast(toast);
		toast.reset();
	}
	const float shipRadius = getShipRadius(context, entity);
	const Vector3 dest = systems::WarpStagingSystem::calculateWarpDropPoint(
		context, pos.value, fwd, staging.destinationBounds, shipRadius, staging.safeDistance, entity
	);
	launchWarp(context, entity, dest);
}

void processAiStaging(
	GameContext &context, entt::entity entity, const warp::WarpStaging &staging,
	physics::Position &pos, physics::Rotation &rot, physics::Velocity &vel, float dt
) {
	pos.value.x = Clamp(pos.value.x, staging.stagingBounds.min.x, staging.stagingBounds.max.x);
	pos.value.y = Clamp(pos.value.y, staging.stagingBounds.min.y, staging.stagingBounds.max.y);
	pos.value.z = Clamp(pos.value.z, staging.stagingBounds.min.z, staging.stagingBounds.max.z);

	const Vector3 target = game_utils::randomPosInBox(staging.destinationBounds.min, staging.destinationBounds.max);
	const Vector3 aimDir = Vector3Normalize(Vector3Subtract(target, pos.value));
	rot.value = vector3ToRotation(aimDir);

	const Vector3 fwd = getForwardVector(rot.value);
	vel.value = Vector3Add(vel.value, Vector3Scale(fwd, 40.0f * dt));
	const float speed = Vector3Length(vel.value);
	if (speed < staging.launchSpeed) {
		return;
	}

	const float shipRadius = getShipRadius(context, entity);
	const Vector3 dest = systems::WarpStagingSystem::calculateWarpDropPoint(
		context, pos.value, fwd, staging.destinationBounds, shipRadius, staging.safeDistance, entity
	);
	launchWarp(context, entity, dest);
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

	float closestObstacleStopDist = 1e9f;
	bool hitObstacle = false;

	const auto view = context.registry.view<physics::Position, collision::CollisionBody>();
	for (const auto entity : view) {
		if (entity == ignoreEntity) {
			continue;
		}
		const auto& pos = view.get<physics::Position>(entity);
		// Ignore entities in deep space staging (such as ship turrets and staging units)
		if (std::abs(pos.value.z) > context.config.ARENA_SIZE) {
			continue;
		}
		if (context.registry.all_of<warp::WarpStaging>(entity)) {
			continue;
		}
		const auto& body = view.get<collision::CollisionBody>(entity);
		const float aimTolerance = 80.0f;
		const float detectRadius = body.radius + aimTolerance;
		const RayCollision col = GetRayCollisionSphere(ray, pos.value, detectRadius);
		if (col.hit) {
			const float centerDist = Vector3DotProduct(Vector3Subtract(pos.value, ray.position), ray.direction);
			if (centerDist > shipRadius) {
				const float stopDist = centerDist - body.radius - shipRadius - safeDistance;
				if (!hitObstacle || stopDist < closestObstacleStopDist) {
					closestObstacleStopDist = stopDist;
					hitObstacle = true;
				}
			}
		}
	}

	// Default destination is the rear wall furthest from the map center
	const float rearZ = (std::abs(bounds.min.z) > std::abs(bounds.max.z)) ? bounds.min.z : bounds.max.z;
	const float planeDist = (std::abs(ray.direction.z) > 1e-4f)
		? ((rearZ - ray.position.z) / ray.direction.z)
		: 500.0f;

	float targetDist = std::max(50.0f, planeDist);
	if (hitObstacle) {
		targetDist = std::max(50.0f, closestObstacleStopDist);
	}

	Vector3 candidate = Vector3Add(ray.position, Vector3Scale(ray.direction, targetDist));
	candidate.x = Clamp(candidate.x, bounds.min.x, bounds.max.x);
	candidate.y = Clamp(candidate.y, bounds.min.y, bounds.max.y);
	candidate.z = Clamp(candidate.z, bounds.min.z, bounds.max.z);
	return candidate;
}

void systems::WarpStagingSystem::update(GameContext &context, float dt) {
	auto view = context.registry.view<const warp::WarpStaging, physics::Position, physics::Rotation, physics::Velocity>();
	for (auto [entity, staging, pos, rot, vel] : view.each()) {
		if (entity == context.currentPlayer) {
			processPlayerStaging(context, entity, staging, pos, rot, vel, m_stagingToast);
			continue;
		}
		processAiStaging(context, entity, staging, pos, rot, vel, dt);
	}
}
