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
		moveCtrl->value = spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE;
	}
}

namespace {

entt::entity launchPilotShip(GameContext &context, match::Pilot &pilotEntry) {
	const faction::Faction factionVal{pilotEntry.faction};
	const config::Arena *spawnArena = context.config.getSpawnArena(factionVal);
	const config::Arena *battleArena = context.config.getPrimaryBattleArena();
	const geometry::BBox baseBounds = (spawnArena != nullptr) ? spawnArena->bounds : context.config.arena.bounds;
	const geometry::BBox destBounds = (battleArena != nullptr) ? battleArena->bounds : context.config.arena.bounds;

	const bool isLocalHuman = (pilotEntry.id == context.match.getLocalHumanPilotId());
	const bool usePlayerLoadout = isLocalHuman && !context.config.settings.spawnRandomUnitOnRespawn;
	const Vector3 spawnPos = usePlayerLoadout ? baseBounds.getCenter() : game_utils::randomPosInBox(baseBounds);

	entt::entity ship = entt::null;
	if (usePlayerLoadout) {
		ship = spawnPlayer(context, spawnPos, pilotEntry.faction);
	} else {
		ship = spawnRandomUnit(context, spawnPos, factionVal);
		const Color hullTint = (pilotEntry.faction == faction::FAC_BLUE) ? ColorLerp(WHITE, SKYBLUE, 0.1f) : WHITE;
		systems::UnitSpawn::applyFactionTags(context, ship, factionVal, hullTint);
	}

	context.registry.emplace_or_replace<identity::PilotId>(ship, identity::PilotId{pilotEntry.id});
	match::applyShipControlMode(context.registry, ship, pilotEntry.controlMode);
	context.registry.emplace<warp::WarpStaging>(ship, warp::WarpStaging{baseBounds, destBounds, 20.0f});

	const Vector3 toDest = destBounds.getCenter() - spawnPos;
	const Vector3 fallbackAxis = (spawnArena != nullptr) ? spawnArena->battleAxis : context.config.arena.battleAxis;
	const Vector3 aimDir = (Vector3LengthSqr(toDest) > 1e-4f) ? Vector3Normalize(toDest) : fallbackAxis;
	context.registry.emplace_or_replace<physics::Rotation>(ship, vector3ToRotation(aimDir));

	pilotEntry.ship = ship;
	if (isLocalHuman) {
		context.currentPlayer = ship;
	}
	return ship;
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

void systems::UnitSpawn::deployInitialFleet(GameContext &context) {
	for (auto &pilotEntry : context.match.getPilots()) {
		if (context.registry.valid(pilotEntry.ship)) {
			continue;
		}
		launchPilotShip(context, pilotEntry);
	}
	context.match.start();
}

void systems::UnitSpawn::update(GameContext &context, float dt) {
	if (context.match.empty()) {
		return;
	}

	const float respawnDelay = context.config.playerRespawnDelay;
	const bool matchOver = context.match.isOver();
	const match::PilotId localId = context.match.getLocalHumanPilotId();
	for (auto &pilotEntry : context.match.getPilots()) {
		if (context.registry.valid(pilotEntry.ship)) {
			pilotEntry.respawnTimer = 0.0f;
			continue;
		}
		pilotEntry.ship = entt::null;
		if (pilotEntry.id == localId) {
			context.currentPlayer = entt::null;
		}
		if (matchOver || pilotEntry.reservesRemaining <= 0) {
			continue;
		}
		pilotEntry.respawnTimer += dt;
		if (pilotEntry.respawnTimer < respawnDelay) {
			continue;
		}
		pilotEntry.respawnTimer = 0.0f;
		pilotEntry.reservesRemaining -= 1;
		launchPilotShip(context, pilotEntry);
	}
}
