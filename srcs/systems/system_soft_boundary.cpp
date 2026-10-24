#include "systems.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/identity.hpp"
#include "components/warp.hpp"
#include <cmath>

void systems::SoftBoundary::update(GameContext &context, [[maybe_unused]] float dt) {
	const float softBoundaryStart = context.config.ARENA_SIZE * 0.99f;
	const float hardBoundary = context.config.ARENA_SIZE * 1.00f;
	const Vector3 axes[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};

	auto view = context.registry.view<physics::Position, physics::Velocity, identity::tag::Spaceship>(
		entt::exclude<warp::Warp, warp::WarpStaging>
	);

	for (auto entity : view) {
		auto &pos = view.get<physics::Position>(entity);
		auto &vel = view.get<physics::Velocity>(entity);

		const float positions[3] = {pos.value.x, pos.value.y, pos.value.z};
		Vector3 totalBoundaryForce = {0.0f, 0.0f, 0.0f};

		for (int i = 0; i < 3; ++i) {
			const float currentPos = positions[i];
			const float absCurrentPos = std::abs(currentPos);

			if (absCurrentPos < softBoundaryStart) {
				continue;
			}

			const Vector3 surfaceNormal = axes[i] * (currentPos > 0.0f ? -1.0f : 1.0f);
			const float velocityTowardSurface = Vector3DotProduct(vel.value, surfaceNormal * -1.0f);

			if (velocityTowardSurface <= 0.0f) {
				continue;
			}

			const float excess = absCurrentPos - softBoundaryStart;
			const float maxExcess = hardBoundary - softBoundaryStart;
			const float distanceRatio = excess / maxExcess;
			const float forceStrength = distanceRatio * velocityTowardSurface;

			totalBoundaryForce += surfaceNormal * forceStrength;
		}

		vel.value += totalBoundaryForce;

		pos.value.x = Clamp(pos.value.x, -hardBoundary, hardBoundary);
		pos.value.y = Clamp(pos.value.y, -hardBoundary, hardBoundary);
		pos.value.z = Clamp(pos.value.z, -hardBoundary, hardBoundary);

		auto *tVel = context.registry.try_get<spaceship::TargetVelocity>(entity);
		if (tVel == nullptr) {
			continue;
		}

		for (int i = 0; i < 3; ++i) {
			const float currentPos = positions[i];
			const float absCurrentPos = std::abs(currentPos);
			if (absCurrentPos < softBoundaryStart) {
				continue;
			}
			const Vector3 surfaceNormal = axes[i] * (currentPos > 0.0f ? -1.0f : 1.0f);
			const float tVelTowardSurface = Vector3DotProduct(tVel->value, surfaceNormal * -1.0f);
			if (tVelTowardSurface <= 0.0f) {
				continue;
			}
			const float excess = absCurrentPos - softBoundaryStart;
			const float maxExcess = hardBoundary - softBoundaryStart;
			const float distanceRatio = excess / maxExcess;
			tVel->value += surfaceNormal * (distanceRatio * tVelTowardSurface);
		}
	}
}
