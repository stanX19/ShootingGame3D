#include "systems/system_process_move_request.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/render.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <cmath>

void systems::ProcessMoveRequest::update(GameContext &context, float dt) {
    for (auto [entity, vel, tVel] : context.registry.view<physics::Velocity, const spaceship::TargetVelocity>().each()) {
        vel.value = Vector3Lerp(vel.value, tVel.value, Clamp(tVel.lerpSpeed * dt, 0.0f, 1.0f));
    }

    for (auto [entity, rot, tRot] : context.registry.view<physics::Rotation, const spaceship::TargetRotation>(entt::exclude<spaceship::Thruster>).each()) {
        rot.value = QuaternionSlerp(rot.value, tRot.value, Clamp(tRot.slerpSpeed * dt, 0.0f, 1.0f));
    }

	for (auto [entity, rot, tRot, thruster, mass] : context.registry.view<physics::Rotation, const spaceship::TargetRotation, const spaceship::Thruster, const physics::Mass>().each()) {
		const float angleDeg = angleDifference(rot, tRot.value);
		if (angleDeg < 0.001f) {
			rot.value = tRot.value;
			continue;
		}
		const float maxTurnRate = (mass.value > 0.001f) ? (thruster.torqueForce / mass.value) : 0.0f;
		const float maxAngleTurned = maxTurnRate * RAD2DEG * dt;
		const float slerpAmount = (angleDeg > 0.001f) ? (maxAngleTurned / angleDeg) : 1.0f;
		rot.value = QuaternionSlerp(rot.value, tRot.value, Clamp(slerpAmount, 0.0f, 1.0f));
    }

	for (auto [entity, rot, tRot, thruster, mass, vel] : context.registry.view<const physics::Rotation, const spaceship::TargetRotation, const spaceship::Thruster, const physics::Mass, physics::Velocity, physics::tag::VelocitySyncRot>().each()) {
		vel.value = getForwardVector(rot.value) * Vector3Length(vel.value);
    }
}

