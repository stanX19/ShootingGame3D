#include "systems/system_ai_shoot_control.hpp"
#include "systems/system_utils.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/weapon.hpp"
#include "components/faction.hpp"
#include "utils/math_utils.hpp"
#include <cmath>

void systems::AiShootControl::update(GameContext &context, [[maybe_unused]] float dt) {
	auto view = context.registry.view<const physics::Position, const weapon::AimDirection, const weapon::AimTarget,
										weapon::tag::IsWeapon, weapon::tag::AIControlledFire>();
	for (auto [entity, position, aimDirection, aimTarget] : view.each())
	{
		if (!aimTargetExists(context, aimTarget) || !context.registry.all_of<physics::Position>(aimTarget.entity)) {
			context.registry.remove<weapon::tag::FireRequest>(entity);
			continue;
		}
		
		const Vector3 targetPos = context.registry.get<physics::Position>(aimTarget.entity).value;
		const Vector3 toTarget = targetPos - position.value;

		const bool isAligned = Vector3DotProduct(aimDirection.value, Vector3Normalize(toTarget)) > cosf(DEG2RAD * 35.0f);
		if (isAligned) {
			context.registry.emplace_or_replace<weapon::tag::FireRequest>(entity);
		} else {
			context.registry.remove<weapon::tag::FireRequest>(entity);
		}
	}
}

