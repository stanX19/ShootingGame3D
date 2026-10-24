#include "systems.hpp"
#include "game_context.hpp"
#include "components/warp.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/camera.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <cmath>
#include <algorithm>

void systems::WarpSystem::update(GameContext &context, float dt) {
	for (auto [entity, warpComp, pos, vel] : context.registry.view<warp::Warp, physics::Position, physics::Velocity>().each()) {
		const Vector3 toDest = Vector3Subtract(warpComp.destination, pos.value);
		const float remainingDist = Vector3DotProduct(toDest, warpComp.direction);

		// Destination reached or crossed
		if (remainingDist <= 0.0f) {
			pos.value = warpComp.destination;
			vel.value = Vector3Scale(warpComp.direction, warpComp.cruiseSpeed);
			if (auto *tVel = context.registry.try_get<spaceship::TargetVelocity>(entity)) {
				tVel->value = vel.value;
			}
			context.registry.remove<warp::Warp>(entity);
			if (context.registry.all_of<camera::CustomCameraPOV>(entity)) {
				context.registry.remove<camera::CustomCameraPOV>(entity);
			}
			continue;
		}

		// Symmetric acceleration and deceleration: a = maxSpeed / accelTime
		const float accelRate = warpComp.maxSpeed / std::max(0.01f, warpComp.accelTime);
		const float currentSpeed = Vector3Length(vel.value);
		const float accelSpeed = currentSpeed + accelRate * dt;

		// Braking speed limit: v^2 - v_cruise^2 = 2 * a * remainingDist
		const float allowedBrakingSpeed = std::sqrt(
			warpComp.cruiseSpeed * warpComp.cruiseSpeed + 2.0f * accelRate * remainingDist
		);

		const float targetSpeed = std::max(
			warpComp.cruiseSpeed,
			std::min(warpComp.maxSpeed, std::min(accelSpeed, allowedBrakingSpeed))
		);
		const Vector3 warpVel = Vector3Scale(warpComp.direction, targetSpeed);
		vel.value = warpVel;
		if (auto *tVel = context.registry.try_get<spaceship::TargetVelocity>(entity)) {
			tVel->value = warpVel;
		}
		if (auto *tRot = context.registry.try_get<spaceship::TargetRotation>(entity)) {
			tRot->value = vector3ToRotation(warpComp.direction);
		}
	}
}
