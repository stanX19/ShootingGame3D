#pragma once

#include "game_context.hpp"
#include <string>

float computeAsteroidMass(float rad);
Vector3 getArenaSizeVec(const GameContext &context);

entt::entity spawnBaseAsteroid(
	GameContext &context,
	float rad,
	const std::string &modelPath,
	float damageVal,
	float massVal,
	float rotLerp = 0.01f
);
