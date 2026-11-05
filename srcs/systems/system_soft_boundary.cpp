#include "systems/system_soft_boundary.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/identity.hpp"
#include "components/warp.hpp"
#include <cmath>

void systems::SoftBoundary::update(GameContext &context, [[maybe_unused]] float dt) {
	const Vector3 axes[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};

	auto view = context.registry.view<physics::Position, physics::Velocity, identity::tag::Spaceship>(
		entt::exclude<warp::Warp, warp::WarpStaging>
	);

	for (auto entity : view) {
		auto &pos = view.get<physics::Position>(entity);
		auto &vel = view.get<physics::Velocity>(entity);

		const config::Arena *arena = context.config.findArenaContaining(pos.value);
		if (arena == nullptr) {
			arena = context.config.findArenaContaining(pos.prevValue);
		}
		if (arena == nullptr) {
			continue;
		}
		const geometry::BBox &bounds = arena->bounds;

		const float positions[3] = {pos.value.x, pos.value.y, pos.value.z};
		Vector3 totalBoundaryForce = {0.0f, 0.0f, 0.0f};
		const float mins[3] = {bounds.min.x, bounds.min.y, bounds.min.z};
		const float maxs[3] = {bounds.max.x, bounds.max.y, bounds.max.z};

		for (int i = 0; i < 3; ++i) {
			const float currentPos = positions[i];
			const float minVal = mins[i];
			const float maxVal = maxs[i];
			const float halfExtent = (maxVal - minVal) * 0.5f;
			const float margin = halfExtent * 0.01f;
			const float softMin = minVal + margin;
			const float softMax = maxVal - margin;

			Vector3 surfaceNormal = Vector3Zeros;
			float excess = 0.0f;
			if (currentPos > softMax) {
				surfaceNormal = axes[i] * -1.0f;
				excess = currentPos - softMax;
			} else if (currentPos < softMin) {
				surfaceNormal = axes[i] * 1.0f;
				excess = softMin - currentPos;
			} else {
				continue;
			}

			const float velocityTowardSurface = Vector3DotProduct(vel.value, surfaceNormal * -1.0f);
			if (velocityTowardSurface <= 0.0f) {
				continue;
			}

			const float distanceRatio = excess / margin;
			const float forceStrength = distanceRatio * velocityTowardSurface;
			totalBoundaryForce += surfaceNormal * forceStrength;
		}

		vel.value += totalBoundaryForce;
		pos.value = bounds.clamp(pos.value);

		auto *tVel = context.registry.try_get<spaceship::TargetVelocity>(entity);
		if (tVel == nullptr) {
			continue;
		}

		for (int i = 0; i < 3; ++i) {
			const float currentPos = positions[i];
			const float minVal = mins[i];
			const float maxVal = maxs[i];
			const float halfExtent = (maxVal - minVal) * 0.5f;
			const float margin = halfExtent * 0.01f;
			const float softMin = minVal + margin;
			const float softMax = maxVal - margin;

			Vector3 surfaceNormal = Vector3Zeros;
			float excess = 0.0f;
			if (currentPos > softMax) {
				surfaceNormal = axes[i] * -1.0f;
				excess = currentPos - softMax;
			} else if (currentPos < softMin) {
				surfaceNormal = axes[i] * 1.0f;
				excess = softMin - currentPos;
			} else {
				continue;
			}

			const float tVelTowardSurface = Vector3DotProduct(tVel->value, surfaceNormal * -1.0f);
			if (tVelTowardSurface <= 0.0f) {
				continue;
			}
			const float distanceRatio = excess / margin;
			tVel->value += surfaceNormal * (distanceRatio * tVelTowardSurface);
		}
	}
}
