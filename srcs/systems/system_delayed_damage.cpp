#include "systems/system_delayed_damage.hpp"
#include "game_context.hpp"
#include "components/combat.hpp"

void systems::DelayedDamage::update(GameContext &context, float dt) {
	for (const auto &[entity, delayedDamage] : context.registry.view<combat::DelayedDamage>().each()) {
		delayedDamage.timeRemaining -= dt;
	}

	for (const auto &[entity, delayedDamage] : context.registry.view<combat::DelayedDamage>(entt::exclude<combat::HP>).each()) {
		context.registry.remove<combat::DelayedDamage>(entity);
	}

	for (const auto &[entity, delayedDamage, hp] : context.registry.view<combat::DelayedDamage, combat::HP>().each()) {
		if (delayedDamage.timeRemaining <= 0) {
			hp.value -= delayedDamage.damage;
			context.registry.remove<combat::DelayedDamage>(entity);
		}
	}
}