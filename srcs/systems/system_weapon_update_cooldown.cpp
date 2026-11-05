#include "systems/system_weapon_update_cooldown.hpp"
#include "game_context.hpp"
#include "components/weapon.hpp"

void systems::WeaponUpdateCooldown::update(GameContext &context, float dt)
{	
	auto cooldownView = context.registry.view<weapon::WeaponCooldown>();
	for (auto entity : cooldownView) {
		auto& cooldown = cooldownView.get<weapon::WeaponCooldown>(entity);

		cooldown.timeSinceLastShot += dt;
	}
}