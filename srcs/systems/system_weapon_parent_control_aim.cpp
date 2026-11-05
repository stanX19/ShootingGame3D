#include "systems/system_weapon_parent_control_aim.hpp"
#include "game_context.hpp"
#include "components/weapon.hpp"
#include <iostream>

void systems::WeaponParentControlAim::update(GameContext& context, [[maybe_unused]] float dt) {
	auto aimTargetView = context.registry.view<weapon::AimTarget>();
	auto view = context.registry.view<weapon::WeaponParent, weapon::AimTarget, weapon::tag::FollowParentAim>();

	for (auto entity : view) {
		auto& wParent = view.get<weapon::WeaponParent>(entity);
		if (aimTargetView.contains(wParent.parent)) {
			view.get<weapon::AimTarget>(entity).entity = aimTargetView.get<weapon::AimTarget>(wParent.parent).entity;
		}
	}
}
