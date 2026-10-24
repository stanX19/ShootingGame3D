#include "game_utils.hpp"
#include "game_context.hpp"
#include "systems.hpp"
#include "components/physics.hpp"
#include "components/identity.hpp"
#include "components/faction.hpp"
#include "components/collision.hpp"
#include "components/warp.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

Vector3 game_utils::randomPosOffCombat(Vector3 playerPos, float combatDist) {
	Vector3 pos;
	do
		pos = randomUnitVector3() * (combatDist + 1500);
	while (Vector3Distance(pos, playerPos) < combatDist + 1000);
	return pos;
}

Vector3 game_utils::randomPosInBox(Vector3 start, Vector3 end) {
	return Vector3{
		randomFloat(start.x, end.x),
		randomFloat(start.y, end.y),
		randomFloat(start.z, end.z)
	};
}

Vector3 game_utils::randomPosInBoxOffThreats(
	Vector3 start,
	Vector3 end,
	const std::vector<Vector3>& threats,
	float combatDist
) {
	if (threats.empty()) {
		return game_utils::randomPosInBox(start, end);
	}

	const float safeDist = combatDist * 0.4f;
	Vector3 bestPos = start;
	float maxDistFound = -1.0f;

	for (int i = 0; i < 50; ++i) {
		const Vector3 candidate = game_utils::randomPosInBox(start, end);
		float minThreatDist = 1e9f;
		for (const auto& threat : threats) {
			const float dist = Vector3Distance(candidate, threat);
			if (dist < minThreatDist) {
				minThreatDist = dist;
			}
		}
		if (minThreatDist >= safeDist) {
			return candidate;
		}
		if (minThreatDist > maxDistFound) {
			maxDistFound = minThreatDist;
			bestPos = candidate;
		}
	}
	return bestPos;
}

Vector3 game_utils::randomPosInBoxOffCombat(Vector3 start, Vector3 end, Vector3 playerPos, float combatDist) {
	return game_utils::randomPosInBoxOffThreats(start, end, {playerPos}, combatDist);
}


Vector3 game_utils::randomPosInField(float arenaSize)
{
	float x = GetRandomValue(-arenaSize / 2 + 5, arenaSize / 2 - 5);
	float z = GetRandomValue(-arenaSize / 2 + 5, arenaSize / 2 - 5);
	float y = GetRandomValue(-arenaSize / 2 + 5, arenaSize / 2 - 5);
	return Vector3{x, y, z};
}

Vector3 game_utils::getFactionStagingPoint(const GameContext& context, faction::Faction faction) {
	const float halfArena = context.config.ARENA_SIZE * 0.5f;
	const float zSign = (faction.value == faction::FAC_RED) ? +1.0f : -1.0f;
	const float stagingDist = context.config.ARENA_SIZE * FactionSpawnRatios::STAGING_ARENA_RATIO;
	return Vector3{
		randomFloat(-0.3f * halfArena, 0.3f * halfArena),
		randomFloat(-0.1f * halfArena, 0.1f * halfArena),
		zSign * stagingDist
	};
}

Vector3 game_utils::getFactionSpawnPoint(const GameContext& context, faction::Faction faction) {
	const BoundingBox bounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.ARENA_SIZE, faction);

	std::vector<Vector3> threats;
	threats.reserve(8);
	const auto shipView = context.registry.view<faction::Faction, physics::Position, identity::tag::Spaceship>();
	for (const auto entity : shipView) {
		const auto& shipFaction = shipView.get<faction::Faction>(entity);
		if ((shipFaction.value & faction.value) == 0 && shipFaction.value != faction::FAC_NONE) {
			threats.push_back(shipView.get<physics::Position>(entity).value);
		}
	}

	return game_utils::randomPosInBoxOffThreats(
		bounds.min,
		bounds.max,
		threats,
		static_cast<float>(context.config.COMBAT_DIST)
	);
}