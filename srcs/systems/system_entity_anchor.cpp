#include "systems/system_entity_anchor.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/anchor.hpp"

void systems::EntityAnchor::update(GameContext& context, float dt) {
	auto parentView = context.registry.view<const physics::Position, const physics::Rotation>();

	for (auto [entity, anchor, pos] : context.registry.view<const anchor::PositionAnchor, physics::Position>().each()) {
		if (parentView.contains(anchor.parent)) {
			const auto& parentPos = parentView.get<const physics::Position>(anchor.parent).value;
			const auto& parentRot = parentView.get<const physics::Rotation>(anchor.parent).value;
			pos.prevValue = pos.value;
			pos.value = parentPos + Vector3RotateByQuaternion(anchor.relpos, parentRot);
			context.registry.emplace_or_replace<physics::Velocity>(entity, (pos.value - pos.prevValue) / dt);
		}
	}

	for (auto [entity, anchor, rot] : context.registry.view<const anchor::RotationAnchor, physics::Rotation>().each()) {
		if (parentView.contains(anchor.parent)) {
			const auto& parentRot = parentView.get<const physics::Rotation>(anchor.parent).value;
			const Quaternion prevRot = rot.value;
			context.registry.emplace_or_replace<physics::PrevRotation>(entity, rot.value);
			rot.value = QuaternionMultiply(parentRot, anchor.relrot);
			const Quaternion relRot = QuaternionMultiply(QuaternionInvert(prevRot), rot.value);
			context.registry.emplace_or_replace<physics::RotationVelocity>(entity, QuaternionNormalize(QuaternionScale(relRot, 1.0f / dt)));
		}
	}
}

