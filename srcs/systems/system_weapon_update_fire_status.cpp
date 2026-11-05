#include "systems/system_weapon_update_fire_status.hpp"
#include "game_context.hpp"
#include "components/weapon.hpp"

void systems::WeaponUpdateFireStatus::update(GameContext &context, [[maybe_unused]] float dt)
{
	// deal with cooldown
	for (auto [entity, justFired, cooldown] : context.registry.view<weapon::JustFired, weapon::WeaponCooldown>().each()) {
		cooldown.timeSinceLastShot = 0;
	}

	// deal with ammo
	for (auto [entity, justFired, ammo] : context.registry.view<weapon::JustFired, weapon::Ammo>(entt::exclude<weapon::ChargedWeapon>).each()) {
		ammo.value -= justFired.ammoCount;
	}

	// remove the tag
	for (auto [entity, justFired] : context.registry.view<weapon::JustFired>().each()) {
		context.registry.remove<weapon::JustFired>(entity);
	}
}