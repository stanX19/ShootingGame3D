#include "systems.hpp"
#include "game_context.hpp"
#include "game_utils.hpp"
#include "entities.hpp"
#include "components/physics.hpp"
#include "components/render.hpp"
#include "components/identity.hpp"
#include "components/faction.hpp"
#include "components/warp.hpp"
#include "utils/color_utils.hpp"
#include "utils/vector_rotation_utils.hpp"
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
		const Vector3 stagingPos = game_utils::getFactionStagingPoint(context, faction);
		const entt::entity unit = spawnRandomUnit(context, stagingPos, faction);
		applyFactionTags(context, unit, faction, bodyColor);
		const BoundingBox stagingBounds = systems::UnitSpawn::getFactionStagingBounds(context.config.ARENA_SIZE, faction);
		const BoundingBox destBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.ARENA_SIZE, faction);
		context.registry.emplace<warp::WarpStaging>(unit, warp::WarpStaging{stagingBounds, destBounds, 20.0f});

		const Vector3 destCenter = game_utils::randomPosInBox(
			destBounds.min,
			destBounds.max,
			static_cast<int>(unit)
		);
		const Vector3 toDest = Vector3Subtract(destCenter, stagingPos);
		const Vector3 aimDir = (Vector3LengthSqr(toDest) > 1e-4f) ? Vector3Normalize(toDest) : Vector3{0.0f, 0.0f, 1.0f};
		context.registry.emplace_or_replace<physics::Rotation>(unit, vector3ToRotation(aimDir));
	}
}

} // namespace

BoundingBox systems::UnitSpawn::getFactionSpawnBounds(float arenaSize, faction::Faction faction) {
	const float halfArena = arenaSize * 0.5f;
	const float zSign = (faction.value == faction::FAC_RED) ? +1.0f : -1.0f;
	const float minXRatio = game_utils::FactionSpawnRatios::MIN_X;
	const float maxXRatio = game_utils::FactionSpawnRatios::MAX_X;
	const float minYRatio = game_utils::FactionSpawnRatios::MIN_Y;
	const float maxYRatio = game_utils::FactionSpawnRatios::MAX_Y;
	const float minZDistRatio = game_utils::FactionSpawnRatios::MIN_Z;
	const float maxZDistRatio = game_utils::FactionSpawnRatios::MAX_Z;
	const float zA = zSign * (minZDistRatio * halfArena);
	const float zB = zSign * (maxZDistRatio * halfArena);
	return BoundingBox{
		Vector3{minXRatio * halfArena, minYRatio * halfArena, std::min(zA, zB)},
		Vector3{maxXRatio * halfArena, maxYRatio * halfArena, std::max(zA, zB)}
	};
}

BoundingBox systems::UnitSpawn::getFactionStagingBounds(float arenaSize, faction::Faction faction) {
	const float zSign = (faction.value == faction::FAC_RED) ? +1.0f : -1.0f;
	const float stagingDist = arenaSize * game_utils::FactionSpawnRatios::STAGING_ARENA_RATIO;
	const float halfDepth = 600.0f;
	return BoundingBox{
		Vector3{-0.5f * arenaSize, -0.3f * arenaSize, zSign * stagingDist - halfDepth},
		Vector3{+0.5f * arenaSize, +0.3f * arenaSize, zSign * stagingDist + halfDepth}
	};
}

void systems::UnitSpawn::update(GameContext& context, [[maybe_unused]] float dt) {
	spawnFactionUnits(context, {faction::FAC_BLUE}, ColorLerp(WHITE, SKYBLUE, 0.1f));
	spawnFactionUnits(context, {faction::FAC_RED}, WHITE);
}
