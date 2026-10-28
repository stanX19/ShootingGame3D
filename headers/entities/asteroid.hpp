#pragma once

#include "game_context.hpp"
#include "geometry/bbox.hpp"
#include <string>

float computeAsteroidMass(float rad);
geometry::BBox getAsteroidDisappearBound(const GameContext &context);
Vector3 getArenaSizeVec(const GameContext &context);

entt::entity spawnBaseAsteroid(
	GameContext &context,
	float rad,
	const std::string &modelPath,
	float damageVal,
	float massVal,
	float rotLerp = 0.01f
);
