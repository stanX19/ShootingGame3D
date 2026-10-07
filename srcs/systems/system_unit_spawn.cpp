#include "systems.hpp"
#include "game_context.hpp"
#include "game_utils.hpp"
#include "entities.hpp"
#include "components/physics.hpp"
#include "components/render.hpp"
#include "components/identity.hpp"
#include "components/faction.hpp"
#include "utils/color_utils.hpp"
#include <algorithm>

namespace {

void applyFactionTags(GameContext& context, entt::entity entity, faction::Faction faction, Color bodyColor) {
	context.registry.emplace_or_replace<faction::Faction>(entity, faction);
	render::RenderBody* body = context.registry.try_get<render::RenderBody>(entity);
	if (body) {
		body->color = bodyColor;
	}
}

void spawnFactionUnits(GameContext& context, faction::Faction faction, Color bodyColor) {
	auto view = context.registry.view<faction::Faction, identity::tag::Spaceship>();
	int factionCount = 0;
	for (auto entity : view) {
		if (view.get<faction::Faction>(entity).value == faction.value) {
			factionCount++;
		}
	}

	const int reservedSlots = (faction.value == faction::FAC_BLUE && !context.registry.valid(context.currentPlayer)) ? 1 : 0;
	const int toSpawn = std::max(0, context.config.UNIT_COUNT - factionCount - reservedSlots);
	for (int i = 0; i < toSpawn; ++i) {
		Vector3 spawnPos = game_utils::getFactionSpawnPoint(context, faction);
		entt::entity unit = spawnRandomUnit(context, spawnPos, faction);
		applyFactionTags(context, unit, faction, bodyColor);
	}
}

} // namespace

void systems::UnitSpawn::update(GameContext& context, [[maybe_unused]] float dt) {
	spawnFactionUnits(context, {faction::FAC_BLUE}, ColorLerp(WHITE, SKYBLUE, 0.1f));
	spawnFactionUnits(context, {faction::FAC_RED}, WHITE);
}
