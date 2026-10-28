#ifndef GAME_UTILS_HPP
#define GAME_UTILS_HPP
#include "includes.hpp"
#include "utils.hpp"
#include "geometry/bbox.hpp"
#include <vector>
#include "components/faction.hpp"

struct GameContext;

namespace game_utils {
	struct FactionSpawnRatios {
		static constexpr float MIN_X = -0.8f;
		static constexpr float MAX_X = +0.8f;
		static constexpr float MIN_Y = -0.2f;
		static constexpr float MAX_Y = +0.2f;
		static constexpr float MIN_Z = 0.8f;
		static constexpr float MAX_Z = 0.9f;
		static constexpr float STAGING_ARENA_RATIO = 5.0f;
	};

	Vector3 randomPosOffCombat(Vector3 playerPos, float combatDist, int seed);
	Vector3 randomPosOffCombat(Vector3 playerPos, float combatDist);
	Vector3 randomPosInBox(const geometry::BBox &box, int seed);
	Vector3 randomPosInBox(const geometry::BBox &box);
	Vector3 randomPosInBox(Vector3 start, Vector3 end, int seed);
	Vector3 randomPosInBox(Vector3 start, Vector3 end);
	Vector3 randomPosInBoxOffCombat(Vector3 start, Vector3 end, Vector3 playerPos, float combatDist, int seed);
	Vector3 randomPosInBoxOffCombat(Vector3 start, Vector3 end, Vector3 playerPos, float combatDist);
	Vector3 randomPosInBoxOffThreats(Vector3 start, Vector3 end, const std::vector<Vector3>& threats, float combatDist, int seed);
	Vector3 randomPosInBoxOffThreats(Vector3 start, Vector3 end, const std::vector<Vector3>& threats, float combatDist);
	Vector3 getFactionSpawnPoint(const GameContext& context, faction::Faction faction);
	Vector3 getFactionStagingPoint(const GameContext& context, faction::Faction faction);
};

#endif