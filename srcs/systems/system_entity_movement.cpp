#include "systems/system_entity_movement.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/anchor.hpp"

void systems::EntityMovement::update(GameContext &context, float dt) {
	for (auto [entity, velocity, scalarAcceleration] : context.registry.view<physics::Velocity, const physics::ScalarAcceleration>(entt::exclude<anchor::PositionAnchor>).each()) {
		velocity.value += Vector3Normalize(velocity.value) * (scalarAcceleration.value * dt);
	}

	for (auto [entity, position, velocity] : context.registry.view<physics::Position, const physics::Velocity>(entt::exclude<anchor::PositionAnchor>).each()) {
		position.prevValue = position.value;
		position.value = position.value + velocity.value * dt;
	}

	for (auto [entity, rotation, rotVel] : context.registry.view<physics::Rotation, const physics::RotationVelocity>(entt::exclude<anchor::RotationAnchor>).each()) {
		const Quaternion delta = QuaternionNlerp(QuaternionIdentity(), rotVel.value, dt);
		physics::PrevRotation *prevRot = context.registry.try_get<physics::PrevRotation>(entity);
		if (prevRot != nullptr) {
			prevRot->value = rotation.value;
		}
		rotation.value = QuaternionNormalize(QuaternionMultiply(rotation.value, delta));
	}
}