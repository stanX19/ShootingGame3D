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
		? context.weaponRegistry.getDefaultWeaponIdForMount("special")
		: context.config.loadout.specialWeapon;
	return loadout;
}

void addPlayerControlTags(GameContext& context, entt::entity player) {
	// Weapon attachment may already install AimTarget on the player entity.
	// Keep the player-control adapter idempotent so the spawn order cannot
	// trigger EnTT's duplicate-component assertion.
	context.registry.emplace_or_replace<weapon::AimTarget>(player);
	context.registry.emplace_or_replace<spaceship::tag::PlayerControlledMove>(player);
	context.registry.emplace<weapon::tag::AIControlledAim>(player);
	context.registry.emplace<weapon::tag::PlayerControlledFire>(player);
	context.registry.emplace<camera::UnitCamera>(player);
	context.registry.emplace_or_replace<combat::Radar>(player, static_cast<float>(context.config.COMBAT_DIST));
	context.registry.emplace_or_replace<combat::Perception>(player);
}

} // namespace

entt::entity spawnPlayer(GameContext& context) {
	const faction::Faction factionVal{faction::FAC_BLUE};
	const config::Arena *spawnArena = context.config.getSpawnArena(factionVal);
	const config::Arena *battleArena = context.config.getPrimaryBattleArena();
	const geometry::BBox baseBounds = (spawnArena != nullptr) ? spawnArena->bounds : context.config.arena.bounds;
	const geometry::BBox destBounds = (battleArena != nullptr) ? battleArena->bounds : context.config.arena.bounds;
	const Vector3 spawnPos = baseBounds.getCenter();
	const entt::entity player = spawnPlayer(context, spawnPos);
	context.registry.emplace<warp::WarpStaging>(player, warp::WarpStaging{baseBounds, destBounds, 20.0f});

	const Vector3 destCenter = destBounds.getCenter();
	const Vector3 toDest = destCenter - spawnPos;
	const Vector3 fallbackAxis = (spawnArena != nullptr) ? spawnArena->battleAxis : context.config.arena.battleAxis;
	const Vector3 aimDir = (Vector3LengthSqr(toDest) > 1e-4f) ? Vector3Normalize(toDest) : fallbackAxis;
	context.registry.emplace_or_replace<physics::Rotation>(player, vector3ToRotation(aimDir));
	return player;
}

entt::entity spawnPlayer(GameContext& context, Vector3 pos, faction::FacVal faction) {
	const std::string unitId = selectedPlayerUnitId(context);
	const auto& playerDefinition = context.config.units().get(unitId);
	const std::size_t mountCount = context.config.spaceship().get(
		playerDefinition.spaceshipReference
	).mounts.size();
	unit::SpawnParams params;
	params.position = pos;
	params.faction = faction;
	params.bodyColor = WHITE;
	params.turretColor = (faction == faction::FAC_RED) ? RED : SKYBLUE;
	params.rotation = vector3ToRotation(Vector3{0, 0, 1});
	params.loadout = makePlayerLoadout(context, mountCount);
	const unit::SpawnedUnit spawned =
		unit::spawnConfiguredUnit(context, unitId, params);
	addPlayerControlTags(context, spawned.entity);
	context.currentPlayer = spawned.entity;
	return spawned.entity;
}
