#include "systems/system_hp_regen.hpp"
#include "game_context.hpp"
#include "components/combat.hpp"

void systems::HpRegen::update(GameContext &context, float dt) {
	auto view = context.registry.view<combat::HP, const combat::HPRegen>();

	for (auto entity : view) {
		combat::HP& hp = view.get<combat::HP>(entity);
		const combat::HPRegen& regen = view.get<const combat::HPRegen>(entity);
		
		hp.value = Clamp(hp.value + regen.value * dt, 0, hp.maxValue);
	}
}

