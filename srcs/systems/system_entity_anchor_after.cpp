#include "systems/system_entity_anchor_after.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/anchor.hpp"
#include "components/combat.hpp"

void systems::EntityAnchorRelease::update(GameContext& context, float dt) {
	for (auto [entity, anchor, pos] : context.registry.view<const anchor::PositionAnchor, const physics::Position>().each()) {
		if (!context.registry.valid(anchor.parent)) {
			context.registry.emplace_or_replace<physics::Velocity>(entity, physics::Velocity{(pos.value - pos.prevValue) / dt});
			context.registry.remove<anchor::PositionAnchor>(entity);
		}
	}

	for (auto [entity, anchor] : context.registry.view<const anchor::DeathAnchor>().each()) {
		if (!context.registry.valid(anchor.parent)) {
			context.registry.emplace_or_replace<combat::DelayedDamage>(entity, anchor.delay, 10000000000.0f);
			context.registry.remove<anchor::DeathAnchor>(entity);
		}
	}
}

