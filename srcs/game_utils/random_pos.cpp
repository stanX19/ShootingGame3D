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
#include <random>

Vector3 game_utils::randomPosOffCombat(Vector3 playerPos, float combatDist, int seed) {
	std::mt19937 rng(static_cast<unsigned int>(seed));
	std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
	Vector3 pos;
	do {
		Vector3 v{dist(rng), dist(rng), dist(rng)};
		while (Vector3LengthSqr(v) < 0.0001f || Vector3LengthSqr(v) > 1.0f) {
			v = Vector3{dist(rng), dist(rng), dist(rng)};
		}
		pos = Vector3Normalize(v) * (combatDist + 1500.0f);
	} while (Vector3Distance(pos, playerPos) < combatDist + 1000.0f);
	return pos;
}

Vector3 game_utils::randomPosOffCombat(Vector3 playerPos, float combatDist) {
	return game_utils::randomPosOffCombat(playerPos, combatDist, std::rand());
}

Vector3 game_utils::randomPosInBox(Vector3 start, Vector3 end, int seed) {
	std::mt19937 rng(static_cast<unsigned int>(seed));
	std::uniform_real_distribution<float> distX(std::min(start.x, end.x), std::max(start.x, end.x));
	std::uniform_real_distribution<float> distY(std::min(start.y, end.y), std::max(start.y, end.y));
	std::uniform_real_distribution<float> distZ(std::min(start.z, end.z), std::max(start.z, end.z));
	return Vector3{
		distX(rng),
		distY(rng),
		distZ(rng)
	};
}

Vector3 game_utils::randomPosInBox(Vector3 start, Vector3 end) {
	return game_utils::randomPosInBox(start, end, std::rand());
}

Vector3 game_utils::randomPosInBoxOffThreats(
	Vector3 start,
	Vector3 end,
	const std::vector<Vector3>& threats,
	float combatDist,
	int seed
) {
	if (threats.empty()) {
		return game_utils::randomPosInBox(start, end, seed);
	}

	std::mt19937 rng(static_cast<unsigned int>(seed));
	std::uniform_real_distribution<float> distX(std::min(start.x, end.x), std::max(start.x, end.x));
	std::uniform_real_distribution<float> distY(std::min(start.y, end.y), std::max(start.y, end.y));
	std::uniform_real_distribution<float> distZ(std::min(start.z, end.z), std::max(start.z, end.z));

	const float safeDist = combatDist * 0.4f;
	Vector3 bestPos = start;
	float maxDistFound = -1.0f;

	for (int i = 0; i < 50; ++i) {
		const Vector3 candidate{distX(rng), distY(rng), distZ(rng)};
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

Vector3 game_utils::randomPosInBoxOffThreats(
	Vector3 start,
	Vector3 end,
	const std::vector<Vector3>& threats,
	float combatDist
) {
	return game_utils::randomPosInBoxOffThreats(start, end, threats, combatDist, std::rand());
}

Vector3 game_utils::randomPosInBoxOffCombat(Vector3 start, Vector3 end, Vector3 playerPos, float combatDist, int seed) {
	return game_utils::randomPosInBoxOffThreats(start, end, {playerPos}, combatDist, seed);
}

Vector3 game_utils::randomPosInBoxOffCombat(Vector3 start, Vector3 end, Vector3 playerPos, float combatDist) {
	return game_utils::randomPosInBoxOffCombat(start, end, playerPos, combatDist, std::rand());
}

Vector3 game_utils::randomPosInField(float arenaSize, int seed)
{
	std::mt19937 rng(static_cast<unsigned int>(seed));
	const float half = arenaSize * 0.5f - 5.0f;
	std::uniform_real_distribution<float> dist(-half, half);
	return Vector3{dist(rng), dist(rng), dist(rng)};
}

Vector3 game_utils::randomPosInField(float arenaSize)
{
	return game_utils::randomPosInField(arenaSize, std::rand());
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