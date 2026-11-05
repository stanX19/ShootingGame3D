#include "systems/system_weapon_parent_control_shoot.hpp"
#include "game_context.hpp"
#include "components/weapon.hpp"
#include <iostream>

void systems::WeaponParentControlShoot::update(GameContext& context, [[maybe_unused]] float dt) {
	auto isFiringView = context.registry.view<weapon::tag::FireRequest>();
	auto view = context.registry.view<weapon::WeaponParent, weapon::tag::FollowParentAim>();

	for (auto entity : view) {
		auto& wParent = view.get<weapon::WeaponParent>(entity);
		if (isFiringView.contains(wParent.parent)) {
			context.registry.emplace_or_replace<weapon::tag::FireRequest>(entity);
			// std::cout << "Updated: firing" << std::endl;
		}
	}
}
