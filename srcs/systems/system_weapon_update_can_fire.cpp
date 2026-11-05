#include "systems/system_weapon_update_can_fire.hpp"
#include "game_context.hpp"
#include "components/weapon.hpp"

void systems::WeaponUpdateCanFire::update(GameContext &context, [[maybe_unused]] float dt)
{
	// mark all weapons as CanFire
	for (auto entity : context.registry.view<weapon::tag::IsWeapon>()) {
		context.registry.emplace_or_replace<weapon::tag::CanFire>(entity);
	}

	// Remove CanFire if cooldown not ready
	for (auto [entity, cooldown] : context.registry.view<const weapon::WeaponCooldown, weapon::tag::IsWeapon>().each()) {
		if (cooldown.timeSinceLastShot < cooldown.shootCooldown) {
			context.registry.remove<weapon::tag::CanFire>(entity);
		}
	}

	// Remove CanFire if out of ammo
	for (auto [entity, ammo] : context.registry.view<const weapon::Ammo, weapon::tag::IsWeapon>(entt::exclude<weapon::ChargedWeapon>).each()) {
		if (ammo.value < 1.0f) {
			context.registry.remove<weapon::tag::CanFire>(entity);
		}
	}

	for (auto [entity, ammo, charge] : context.registry.view<const weapon::Ammo, const weapon::ChargedWeapon, weapon::tag::IsWeapon>().each()) {
		const float ammoNeeded = charge.chargeAmmo * (1.0f - charge.currentCharge / charge.totalChargeNeeded);
		if (ammo.value < ammoNeeded - 1e-6f) {
			context.registry.remove<weapon::tag::CanFire>(entity);
		}
	}
}

