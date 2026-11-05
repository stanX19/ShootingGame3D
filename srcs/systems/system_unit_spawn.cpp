#include "systems/system_unit_spawn.hpp"
#include "game_context.hpp"
#include "game_utils.hpp"
#include "entities.hpp"
#include "components/physics.hpp"
#include "components/render.hpp"
#include "components/identity.hpp"
#include "components/faction.hpp"
#include "components/spaceship.hpp"
#include "components/warp.hpp"
#include "utils/color_utils.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <algorithm>

void systems::UnitSpawn::applyFactionTags(GameContext& context, entt::entity entity, faction::Faction faction, Color bodyColor) {
	context.registry.emplace_or_replace<faction::Faction>(entity, faction);
	render::RenderBody* body = context.registry.try_get<render::RenderBody>(entity);
	if (body) {
		body->color = bodyColor;
	}
	auto* moveCtrl = context.registry.try_get<spaceship::AIMoveControl>(entity);
	if (moveCtrl != nullptr) {
		moveCtrl->value = (faction.value == faction::FAC_RED)
			? spaceship::AIMoveControl::Type::OBSTACLE_AVOIDANCE
			: spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE;
	}
}

namespace {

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
	const config::Arena *spawnArena = context.config.getSpawnArena(faction);
	const config::Arena *battleArena = context.config.getPrimaryBattleArena();
	const geometry::BBox baseBounds = (spawnArena != nullptr) ? spawnArena->bounds : context.config.arena.bounds;
	const geometry::BBox destBounds = (battleArena != nullptr) ? battleArena->bounds : context.config.arena.bounds;

	for (int i = 0; i < toSpawn; ++i) {
		const Vector3 spawnPos = game_utils::randomPosInBox(baseBounds);
		const entt::entity unit = spawnRandomUnit(context, spawnPos, faction);
		systems::UnitSpawn::applyFactionTags(context, unit, faction, bodyColor);
		context.registry.emplace<warp::WarpStaging>(unit, warp::WarpStaging{baseBounds, destBounds, 20.0f});

		const Vector3 toDest = destBounds.getCenter() - spawnPos;
		const Vector3 fallbackAxis = (spawnArena != nullptr) ? spawnArena->battleAxis : context.config.arena.battleAxis;
		const Vector3 aimDir = (Vector3LengthSqr(toDest) > 1e-4f) ? Vector3Normalize(toDest) : fallbackAxis;
		context.registry.emplace_or_replace<physics::Rotation>(unit, vector3ToRotation(aimDir));
	}
}

} // namespace

geometry::BBox systems::UnitSpawn::getFactionSpawnBounds(const config::Arena &arena, faction::Faction faction) {
	const Vector3 center = arena.bounds.getCenter();
	const Vector3 half = arena.bounds.getHalfExtents();
	const Vector3 &axis = arena.battleAxis;

	int axisIdx = 2;
	if (std::abs(axis.x) >= std::abs(axis.y) && std::abs(axis.x) >= std::abs(axis.z)) {
		axisIdx = 0;
	} else if (std::abs(axis.y) >= std::abs(axis.z)) {
		axisIdx = 1;
	}

	const float axisSign = ((axisIdx == 0 ? axis.x : (axisIdx == 1 ? axis.y : axis.z)) >= 0.0f) ? 1.0f : -1.0f;
	const float factionSign = (faction.value == faction::FAC_RED) ? +1.0f : -1.0f;
	const float netSign = axisSign * factionSign;

	const float halfBattleAxis = (axisIdx == 0 ? half.x : (axisIdx == 1 ? half.y : half.z));
	const float distA = netSign * (game_utils::FactionSpawnRatios::MIN_Z * halfBattleAxis);
	const float distB = netSign * (game_utils::FactionSpawnRatios::MAX_Z * halfBattleAxis);
	const float minBattle = std::min(distA, distB);
	const float maxBattle = std::max(distA, distB);

	if (axisIdx == 0) {
		return geometry::BBox{
			Vector3{center.x + minBattle, center.y + game_utils::FactionSpawnRatios::MIN_Y * half.y, center.z + game_utils::FactionSpawnRatios::MIN_X * half.z},
			Vector3{center.x + maxBattle, center.y + game_utils::FactionSpawnRatios::MAX_Y * half.y, center.z + game_utils::FactionSpawnRatios::MAX_X * half.z}
		};
	} else if (axisIdx == 1) {
		return geometry::BBox{
			Vector3{center.x + game_utils::FactionSpawnRatios::MIN_X * half.x, center.y + minBattle, center.z + game_utils::FactionSpawnRatios::MIN_Y * half.z},
			Vector3{center.x + game_utils::FactionSpawnRatios::MAX_X * half.x, center.y + maxBattle, center.z + game_utils::FactionSpawnRatios::MAX_Y * half.z}
		};
	}
	return geometry::BBox{
		Vector3{center.x + game_utils::FactionSpawnRatios::MIN_X * half.x, center.y + game_utils::FactionSpawnRatios::MIN_Y * half.y, center.z + minBattle},
		Vector3{center.x + game_utils::FactionSpawnRatios::MAX_X * half.x, center.y + game_utils::FactionSpawnRatios::MAX_Y * half.y, center.z + maxBattle}
	};
}

geometry::BBox systems::UnitSpawn::getFactionStagingBounds(const config::Arena &arena, faction::Faction faction) {
	const Vector3 center = arena.bounds.getCenter();
	const Vector3 half = arena.bounds.getHalfExtents();
	const Vector3 &axis = arena.battleAxis;

	int axisIdx = 2;
	if (std::abs(axis.x) >= std::abs(axis.y) && std::abs(axis.x) >= std::abs(axis.z)) {
		axisIdx = 0;
	} else if (std::abs(axis.y) >= std::abs(axis.z)) {
		axisIdx = 1;
	}

	const float axisSign = ((axisIdx == 0 ? axis.x : (axisIdx == 1 ? axis.y : axis.z)) >= 0.0f) ? 1.0f : -1.0f;
	const float factionSign = (faction.value == faction::FAC_RED) ? +1.0f : -1.0f;
	const float netSign = axisSign * factionSign;

	const float halfBattleAxis = (axisIdx == 0 ? half.x : (axisIdx == 1 ? half.y : half.z));
	const float halfDepth = 600.0f;
	const float stagingCenterDist = halfBattleAxis * (2.0f * game_utils::FactionSpawnRatios::STAGING_ARENA_RATIO) + halfDepth;
	if (axisIdx == 0) {
		const float stagingX = center.x + netSign * stagingCenterDist;
		return geometry::BBox{
			Vector3{stagingX - halfDepth, center.y - 0.6f * half.y, center.z - 1.0f * half.z},
			Vector3{stagingX + halfDepth, center.y + 0.6f * half.y, center.z + 1.0f * half.z}
		};
	} else if (axisIdx == 1) {
		const float stagingY = center.y + netSign * stagingCenterDist;
		return geometry::BBox{
			Vector3{center.x - 1.0f * half.x, stagingY - halfDepth, center.z - 1.0f * half.z},
			Vector3{center.x + 1.0f * half.x, stagingY + halfDepth, center.z + 1.0f * half.z}
		};
	}
	const float stagingZ = center.z + netSign * stagingCenterDist;
	return geometry::BBox{
		Vector3{center.x - 1.0f * half.x, center.y - 0.6f * half.y, stagingZ - halfDepth},
		Vector3{center.x + 1.0f * half.x, center.y + 0.6f * half.y, stagingZ + halfDepth}
	};
}

void systems::UnitSpawn::update(GameContext& context, [[maybe_unused]] float dt) {
	spawnFactionUnits(context, {faction::FAC_BLUE}, ColorLerp(WHITE, SKYBLUE, 0.1f));
	spawnFactionUnits(context, {faction::FAC_RED}, WHITE);
}
