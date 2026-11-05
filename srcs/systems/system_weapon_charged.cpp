#include "systems/system_weapon_update_charged.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/weapon.hpp"
#include "components/render.hpp"
#include "components/lifetime.hpp"
#include "components/anchor.hpp"
#include <iostream>

namespace {
	entt::entity createChargeEffectEntity(
		GameContext &context,
		entt::entity weaponEntity,
		const Vector3 &position,
		float chargeRatio,
		float remainingTime,
		Color color
	) {
		entt::entity chargeEffectEntity = context.registry.create();

		const float chargeRadius = 0.5f * (1.0f - chargeRatio); // linear scale for now

		context.registry.emplace<render::RenderBody>(chargeEffectEntity, render::RenderBody{
			context.modelManager.createSphere(),
			color,
			chargeRadius
		});
		context.registry.emplace<lifetime::Lifespan>(chargeEffectEntity, lifetime::Lifespan{remainingTime});
		context.registry.emplace<render::RadiusExpand>(chargeEffectEntity, render::RadiusExpand{-chargeRadius / remainingTime});
		context.registry.emplace<physics::Position>(chargeEffectEntity, position);
		context.registry.emplace<anchor::PositionAnchor>(chargeEffectEntity, weaponEntity, Vector3{0.0f, 0.0f, 0.0f});
		context.registry.emplace<anchor::DeathAnchor>(chargeEffectEntity, weaponEntity, 0.25f);

		return chargeEffectEntity;
	}
}

void systems::WeaponUpdateCharged::update(GameContext &context, [[maybe_unused]] float dt)
{
	auto view = context.registry.view<const weapon::Weapon, const physics::Position, weapon::ChargedWeapon>();

	for (auto [entity, weapon, position, chargedWeapon] : view.each())
	{
		const bool isCharging = chargedWeapon.currentCharge && chargedWeapon.currentCharge < chargedWeapon.totalChargeNeeded;
		if (isCharging && chargedWeapon.chargeEffectEntity == entt::null) {
			chargedWeapon.chargeEffectEntity = createChargeEffectEntity(
				context,
				entity,
				position.value,
				chargedWeapon.currentCharge / chargedWeapon.totalChargeNeeded,
				chargedWeapon.totalChargeNeeded - chargedWeapon.currentCharge,
				chargedWeapon.effectColor
			);
		} else if (!isCharging && chargedWeapon.chargeEffectEntity != entt::null) {
			if (context.registry.valid(chargedWeapon.chargeEffectEntity))
				context.registry.destroy(chargedWeapon.chargeEffectEntity);
			chargedWeapon.chargeEffectEntity = entt::null;
		}
	}
}
