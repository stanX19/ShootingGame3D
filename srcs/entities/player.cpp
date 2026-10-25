#include "entities.hpp"
#include "components/faction.hpp"
#include "components/camera.hpp"
#include "components/warp.hpp"
#include "systems.hpp"
#include "game_utils.hpp"
#include "utils.hpp"

#include <stdexcept>
#include <string>

namespace {

std::string selectedPlayerUnitId(const GameContext& context) {
	const std::string id = context.config.getString("loadout.shipId", "");
	if (id.empty())
		throw std::invalid_argument("PLAYER: loadout.shipId is required");
	if (!context.config.units().contains(id))
		throw std::invalid_argument(
			"PLAYER: loadout.shipId references an unknown unit: " + id
		);
	return id;
}

unit::Loadout makePlayerLoadout(
	GameContext& context,
	std::size_t mountCount
) {
	unit::Loadout loadout;
	loadout.turretWeapons.resize(mountCount, "basic");
	for (std::size_t index = 0; index < mountCount; ++index) {
		if (index < context.config.loadout.turretWeapons.size()
			&& !context.config.loadout.turretWeapons[index].empty())
			loadout.turretWeapons[index] =
				context.config.loadout.turretWeapons[index];
	}
	loadout.specialWeapon = context.config.loadout.specialWeapon.empty()
		? "missileBasic"
		: context.config.loadout.specialWeapon;
	return loadout;
}

void addPlayerControlTags(GameContext& context, entt::entity player) {
	// Weapon attachment may already install AimTarget on the player entity.
	// Keep the player-control adapter idempotent so the spawn order cannot
	// trigger EnTT's duplicate-component assertion.
	context.registry.emplace_or_replace<weapon::AimTarget>(player);
	context.registry.emplace<weapon::tag::AIControlledAim>(player);
	context.registry.emplace<weapon::tag::PlayerControlledFire>(player);
	context.registry.emplace<camera::UnitCamera>(player);
}

} // namespace

entt::entity spawnPlayer(GameContext& context) {
	const faction::Faction factionVal{faction::FAC_BLUE};
	const Vector3 stagingPos = game_utils::getFactionStagingPoint(context, factionVal);
	const entt::entity player = spawnPlayer(context, stagingPos);
	const BoundingBox stagingBounds = systems::UnitSpawn::getFactionStagingBounds(context.config.ARENA_SIZE, factionVal);
	const BoundingBox destBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.ARENA_SIZE, factionVal);
	context.registry.emplace<warp::WarpStaging>(player, warp::WarpStaging{stagingBounds, destBounds, 20.0f});

	const Vector3 destCenter = Vector3Scale(Vector3Add(destBounds.min, destBounds.max), 0.5f);
	const Vector3 toDest = Vector3Subtract(destCenter, stagingPos);
	const Vector3 aimDir = (Vector3LengthSqr(toDest) > 1e-4f) ? Vector3Normalize(toDest) : Vector3{0.0f, 0.0f, 1.0f};
	context.registry.emplace_or_replace<physics::Rotation>(player, vector3ToRotation(aimDir));
	return player;
}

entt::entity spawnPlayer(GameContext& context, Vector3 pos) {
	const std::string unitId = selectedPlayerUnitId(context);
	const auto& playerDefinition = context.config.units().get(unitId);
	const std::size_t mountCount = context.config.spaceship().get(
		playerDefinition.spaceshipReference
	).mounts.size();
	unit::SpawnParams params;
	params.position = pos;
	params.faction = faction::FAC_BLUE;
	params.bodyColor = WHITE;
	params.turretColor = SKYBLUE;
	params.rotation = vector3ToRotation(Vector3{0, 0, 1});
	params.loadout = makePlayerLoadout(context, mountCount);
	const unit::SpawnedUnit spawned =
		unit::spawnConfiguredUnit(context, unitId, params);
	addPlayerControlTags(context, spawned.entity);
	context.currentPlayer = spawned.entity;
	return spawned.entity;
}
