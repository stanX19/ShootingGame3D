#include "entities.hpp"
#include "entities/unit.hpp"
#include "components/faction.hpp"
#include "components/sound.hpp"
#include "components/identity.hpp"
#include "components/combat.hpp"
#include "components/spaceship.hpp"
#include "components/physics.hpp"
#include "components/score.hpp"
#include "components/effect.hpp"
#include "weapon_registry.hpp"

#include <array>
#include <cctype>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {


bool isKnownWeapon(const GameContext& context, std::string_view id) {
	return !id.empty() && context.weaponRegistry.hasWeapon(std::string(id));
}

std::vector<std::string> randomTurretLoadout(
	const GameContext& context,
	std::string_view unitId,
	int seed
) {
	const auto& definition = context.config.units().get(unitId);
	const auto& mounts = context.config.spaceship().get(definition.spaceshipReference).mounts;
	std::vector<std::string> loadout(mounts.size());
	for (std::size_t i = 0; i < mounts.size(); ++i) {
		loadout[i] = context.weaponRegistry.getRandomWeaponIdForMount(
			mounts[i].category,
			seed + static_cast<int>(i) * 17
		);
	}
	return loadout;
}

std::string resolveWeaponId(
	const GameContext& context,
	std::string_view unitId,
	std::string_view slotType,
	std::string_view mountCategory,
	std::size_t slotIndex,
	const std::string& requestedId,
	std::string_view fallbackId
) {
	if (requestedId.empty())
		return {};
	if (isKnownWeapon(context, requestedId)
		&& context.weaponRegistry.isMountCompatible(std::string(mountCategory), requestedId))
		return requestedId;

	std::cerr << "UNIT: incompatible or unknown " << slotType << " weapon '"
		<< requestedId << "' (requires " << mountCategory << ") for " << unitId << "[" << slotIndex
		<< "]; falling back to '" << fallbackId << "' instead\n";
	if (!isKnownWeapon(context, fallbackId)) {
		std::cerr << "UNIT: fallback weapon '" << fallbackId
			<< "' is unavailable; leaving " << unitId << "[" << slotIndex
			<< "] unarmed\n";
		return {};
	}
	return std::string(fallbackId);
}

void addEnemyControlTags(GameContext& context, entt::entity entity) {
	context.registry.emplace<spaceship::MoveTarget>(entity);
	context.registry.emplace<weapon::tag::AIControlledAim>(entity);
	context.registry.emplace<weapon::tag::AIControlledFire>(entity);
	const auto* factionPtr = context.registry.try_get<faction::Faction>(entity);
	const auto moveType = (factionPtr != nullptr && factionPtr->value == faction::FAC_RED)
		? spaceship::AIMoveControl::Type::OBSTACLE_AVOIDANCE
		: spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE;
	context.registry.emplace<spaceship::AIMoveControl>(entity, moveType);
}

unit::SpawnParams makeSpawnParams(
	const Vector3& position,
	faction::Faction faction,
	turret::TurretControlMode turretControl,
	unit::Loadout loadout
) {
	unit::SpawnParams params;
	params.position = position;
	params.faction = faction.value;
	params.bodyColor = WHITE;
	params.turretColor = WHITE;
	params.turretControl = turretControl;
	params.loadout = std::move(loadout);
	return params;
}

entt::entity spawnEnemyWithLoadout(
	GameContext& context,
	std::string_view unitId,
	const Vector3& position,
	faction::Faction faction,
	turret::TurretControlMode turretControl,
	unit::Loadout loadout
) {
	const unit::SpawnedUnit spawned = unit::spawnConfiguredUnit(
		context,
		unitId,
		makeSpawnParams(position, faction, turretControl, std::move(loadout))
	);
	addEnemyControlTags(context, spawned.entity);
	return spawned.entity;
}

} // namespace

entt::entity unit::SpawnedUnit::turret(std::size_t index) const {
	if (index >= turrets.size())
		throw std::out_of_range("UNIT: turret index out of range");
	return turrets[index];
}

unit::SpawnedUnit unit::spawnConfiguredUnit(
	GameContext& context,
	std::string_view unitId,
	const unit::SpawnParams& params
) {
	const auto& definition = context.config.units().get(unitId);
	spaceship::factory::SpawnParams spaceshipParams;
	spaceshipParams.position = params.position;
	spaceshipParams.radius = definition.stats.collisionRadius;
	spaceshipParams.bodyColor = params.bodyColor;
	spaceshipParams.turretColor = params.turretColor;
	spaceshipParams.rotation = params.rotation;
	spaceshipParams.faction = params.faction;
	spaceshipParams.turretControl = params.turretControl;

	const auto assembly = spaceship::factory::spawnConfiguredSpaceship(
		context,
		definition.spaceshipReference,
		spaceshipParams
	);
	const entt::entity entity = assembly.entity;
	const auto& stats = definition.stats;
	const auto& effects = definition.effects;

	context.registry.emplace<combat::HP>(entity, stats.hp);
	context.registry.emplace<combat::HPRegen>(entity, stats.hpRegen);
	context.registry.emplace<combat::EnergyShield>(entity, stats.shield);
	context.registry.emplace<combat::EnergyShieldRegen>(entity, stats.shieldRegen);
	context.registry.emplace<combat::Damage>(entity, stats.damage);
	context.registry.emplace<spaceship::MaxSpeed>(entity, stats.maxSpeed);
	context.registry.emplace<physics::Mass>(entity, stats.mass);
	const float baseAccel = stats.maxSpeed * 0.5f;
	const float forwardForce = baseAccel * stats.mass;
	const float torqueForce = stats.baseTurnSpeed * stats.mass;
	context.registry.emplace<spaceship::Thruster>(entity, spaceship::Thruster{forwardForce, torqueForce});
	context.registry.emplace<score::Score>(entity, stats.score);
	context.registry.emplace<score::KilledScore>(entity, stats.killedScore);
	context.registry.emplace<effect::ExplodeOnDeath>(
		entity,
		effect::ExplodeOnDeath::createFromStartEndRad(
			stats.collisionRadius * 0.7f,
			stats.collisionRadius * 10.0f * effects.explosionRadiusScale,
			stats.damage
		)
	);
	context.registry.emplace<sound::DeathSound>(
		entity,
		sound::RANDOM_EXPLOSION,
		stats.collisionRadius * effects.deathSoundRadiusScale
	);
	context.registry.emplace<identity::Name>(entity, definition.name);
	context.registry.emplace<combat::Radar>(entity, static_cast<float>(context.config.COMBAT_DIST));
	context.registry.emplace<combat::Perception>(entity);

	const auto& spaceshipDef = context.config.spaceship().get(definition.spaceshipReference);
	for (std::size_t index = 0;
		index < params.loadout.turretWeapons.size()
		&& index < assembly.turrets.size();
		++index) {
		const std::string& mountCategory = (index < spaceshipDef.mounts.size())
			? spaceshipDef.mounts[index].category
			: "light";
		const std::string fallbackId = context.weaponRegistry.getDefaultWeaponIdForMount(mountCategory);
		const std::string weaponId = resolveWeaponId(
			context,
			unitId,
			"turret",
			mountCategory,
			index,
			params.loadout.turretWeapons[index],
			fallbackId
		);
		if (weaponId.empty())
			continue;
		context.weaponRegistry.emplaceWeaponById(
			context,
			assembly.turret(index),
			weaponId
		);
	}
	const std::string defaultSpecialId = context.weaponRegistry.getDefaultWeaponIdForMount("special");
	const std::string specialWeaponId = resolveWeaponId(
		context,
		unitId,
		"special",
		"special",
		0,
		params.loadout.specialWeapon,
		defaultSpecialId
	);
	if (!specialWeaponId.empty()) {
		context.weaponRegistry.emplaceWeaponById(
			context,
			entity,
			specialWeaponId
		);
		context.registry.emplace<weapon::tag::IsSpecialWeapon>(entity);
	}

	return unit::SpawnedUnit{assembly.entity, assembly.turrets};
}

entt::entity spawnUnit(
	GameContext& context,
	const Vector3& pos,
	faction::Faction faction
) {
	const int seed = GetRandomValue(0, 1000);
	unit::Loadout loadout;
	loadout.turretWeapons = randomTurretLoadout(
		context,
		"basic",
		seed
	);
	loadout.specialWeapon = context.weaponRegistry.getRandomWeaponIdForMount("special", seed);
	return spawnEnemyWithLoadout(
		context,
		"basic",
		pos,
		faction,
		turret::TurretControlMode::FollowParent,
		std::move(loadout)
	);
}

entt::entity spawnFighterUnit(
	GameContext& context,
	const Vector3& pos,
	faction::Faction faction
) {
	const int seed = GetRandomValue(0, 1000);
	unit::Loadout loadout;
	loadout.turretWeapons = randomTurretLoadout(context, "fighter", seed);
	loadout.specialWeapon = context.weaponRegistry.getRandomWeaponIdForMount("special", seed);
	return spawnEnemyWithLoadout(
		context,
		"fighter",
		pos,
		faction,
		turret::TurretControlMode::FollowParent,
		std::move(loadout)
	);
}

entt::entity spawnEliteUnit(
	GameContext& context,
	const Vector3& pos,
	faction::Faction faction
) {
	const int seed = GetRandomValue(0, 1000);
	unit::Loadout loadout;
	loadout.turretWeapons = randomTurretLoadout(context, "elite", seed);
	loadout.specialWeapon = context.weaponRegistry.getRandomWeaponIdForMount("special", seed);
	return spawnEnemyWithLoadout(
		context,
		"elite",
		pos,
		faction,
		turret::TurretControlMode::FollowParent,
		std::move(loadout)
	);
}

entt::entity spawnFastEliteUnit(
	GameContext& context,
	const Vector3& pos,
	faction::Faction faction
) {
	const int seed = GetRandomValue(0, 1000);
	unit::Loadout loadout;
	loadout.turretWeapons = randomTurretLoadout(context, "fastElite", seed);
	loadout.specialWeapon = context.weaponRegistry.getRandomWeaponIdForMount("special", seed);
	return spawnEnemyWithLoadout(
		context,
		"fastElite",
		pos,
		faction,
		turret::TurretControlMode::FollowParent,
		std::move(loadout)
	);
}

entt::entity spawnTerminatorUnit(
	GameContext& context,
	const Vector3& pos,
	faction::Faction faction
) {
	const int seed = GetRandomValue(0, 1000);
	unit::Loadout loadout;
	loadout.turretWeapons = randomTurretLoadout(context, "terminator", seed);
	return spawnEnemyWithLoadout(
		context,
		"terminator",
		pos,
		faction,
		turret::TurretControlMode::Autonomous,
		std::move(loadout)
	);
}

entt::entity spawnMothershipUnit(
	GameContext& context,
	const Vector3& pos,
	faction::Faction faction
) {
	const int seed = GetRandomValue(0, 1000);
	unit::Loadout loadout;
	loadout.turretWeapons = randomTurretLoadout(
		context,
		"mothership",
		seed
	);
	for (std::size_t index = 4; index < loadout.turretWeapons.size(); ++index)
		loadout.turretWeapons[index] = "basic";
	loadout.specialWeapon = "flares";
	return spawnEnemyWithLoadout(
		context,
		"mothership",
		pos,
		faction,
		turret::TurretControlMode::FollowParent,
		std::move(loadout)
	);
}

entt::entity spawnInterceptorQuadUnit(
	GameContext& context,
	const Vector3& pos,
	faction::Faction faction
) {
	const int seed = GetRandomValue(0, 1000);
	unit::Loadout loadout;
	loadout.turretWeapons = randomTurretLoadout(context, "interceptor_quad", seed);
	loadout.specialWeapon = context.weaponRegistry.getRandomWeaponIdForMount("special", seed);
	return spawnEnemyWithLoadout(
		context,
		"interceptor_quad",
		pos,
		faction,
		turret::TurretControlMode::FollowParent,
		std::move(loadout)
	);
}

entt::entity spawnHeavyQuadUnit(
	GameContext& context,
	const Vector3& pos,
	faction::Faction faction
) {
	const int seed = GetRandomValue(0, 1000);
	unit::Loadout loadout;
	loadout.turretWeapons = randomTurretLoadout(context, "heavy_quad", seed);
	loadout.specialWeapon = context.weaponRegistry.getRandomWeaponIdForMount("special", seed);
	return spawnEnemyWithLoadout(
		context,
		"heavy_quad",
		pos,
		faction,
		turret::TurretControlMode::FollowParent,
		std::move(loadout)
	);
}

entt::entity spawnRandomUnit(
	GameContext& context,
	const Vector3& pos,
	faction::Faction faction
) {
	typedef entt::entity(*SpawnFn)(GameContext&, const Vector3&, faction::Faction);
	static const std::array<SpawnFn, 8> kSpawners = {
		spawnUnit,
		spawnFighterUnit,
		spawnEliteUnit,
		spawnFastEliteUnit,
		spawnTerminatorUnit,
		spawnMothershipUnit,
		spawnInterceptorQuadUnit,
		spawnHeavyQuadUnit
	};
	const int spawnerIdx = GetRandomValue(0, static_cast<int>(kSpawners.size()) - 1);
	return kSpawners[spawnerIdx](context, pos, faction);
}

