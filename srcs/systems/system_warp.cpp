#include "systems/system_warp.hpp"
#include "game_context.hpp"
#include "components/warp.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/camera.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <cmath>
#include <algorithm>

static void completeWarp(
	GameContext &context,
	entt::entity entity,
	const warp::Warp &warpComp,
	physics::Position &pos,
	physics::Velocity &vel
) {
	pos.value = warpComp.destination;
	vel.value = warpComp.direction * warpComp.cruiseSpeed;
	auto *tVel = context.registry.try_get<spaceship::TargetVelocity>(entity);
	if (tVel != nullptr) {
		tVel->value = vel.value;
	}
	context.registry.remove<warp::Warp>(entity);
	context.registry.remove<camera::CustomCameraPOV>(entity);
}

static void applyWarpStep(
	GameContext &context,
	entt::entity entity,
	const warp::Warp &warpComp,
	physics::Velocity &vel,
	float dt,
	float remainingDist
) {
	const float accelRate = warpComp.maxSpeed / std::max(0.01f, warpComp.accelTime);
	const float currentSpeed = Vector3Length(vel.value);
	const float accelSpeed = currentSpeed + accelRate * dt;
	const float allowedBrakingSpeed = std::sqrt(
		warpComp.cruiseSpeed * warpComp.cruiseSpeed + 2.0f * accelRate * remainingDist
	);
	const float targetSpeed = std::max(
		warpComp.cruiseSpeed,
		std::min(warpComp.maxSpeed, std::min(accelSpeed, allowedBrakingSpeed))
	);
	const Vector3 warpVel = warpComp.direction * targetSpeed;
	vel.value = warpVel;
	const auto [tVel, tRot] = context.registry.try_get<spaceship::TargetVelocity, spaceship::TargetRotation>(entity);
	if (tVel != nullptr) {
		tVel->value = warpVel;
	}
	if (tRot != nullptr) {
		tRot->value = vector3ToRotation(warpComp.direction);
	}
}

void systems::WarpSystem::update(GameContext &context, float dt) {
	for (auto [entity, warpComp, pos, vel] : context.registry.view<warp::Warp, physics::Position, physics::Velocity>().each()) {
		const Vector3 toDest = warpComp.destination - pos.value;
		const float remainingDist = Vector3DotProduct(toDest, warpComp.direction);
		if (remainingDist <= 0.0f) {
			completeWarp(context, entity, warpComp, pos, vel);
			continue;
		}
		applyWarpStep(context, entity, warpComp, vel, dt, remainingDist);
	}
}
