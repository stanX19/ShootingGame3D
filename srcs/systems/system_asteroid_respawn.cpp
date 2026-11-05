#include "systems/system_asteroid_respawn.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/identity.hpp"
#include "components/collision.hpp"
#include "utils/math_utils.hpp"
#include "utils/vector_rotation_utils.hpp"
#include "game_utils.hpp"
#include "entities.hpp"

static constexpr int DEFAULT_TARGET_HAZARDS = 6;
static constexpr int MAX_PLACEMENT_RETRIES = 20;
static constexpr float HAZARD_SPAWN_MARGIN = 30.0f;

static bool isHazardPositionClear(
	const GameContext &context,
	const Vector3 pos,
	const float rad
) {
	const auto asteroidView = context.registry.view<identity::tag::Asteroid, physics::Position, collision::CollisionBody>();
	for (const auto entity : asteroidView) {
		const auto &otherPos = asteroidView.get<physics::Position>(entity).value;
		const float otherRad = asteroidView.get<collision::CollisionBody>(entity).radius;
		const float dist = Vector3Distance(pos, otherPos);
		if (dist < rad + otherRad + HAZARD_SPAWN_MARGIN) {
			return false;
		}
	}
	return true;
}

static Vector3 computeArenaBoundarySpawnPos(const GameContext &context) {
	const Vector3 center = context.config.arena.bounds.getCenter();
	const float arenaRadius = Vector3Length(context.config.arena.bounds.getHalfExtents());
	const float spawnRadius = arenaRadius * 0.45f;
	return center + randomUnitVector3() * spawnRadius;
}

static bool tryPickHazardPlacement(
	const GameContext &context,
	const float rad,
	Vector3 &outPos,
	Vector3 &outDir
) {
	const Vector3 center = context.config.arena.bounds.getCenter();
	for (int attempt = 0; attempt < MAX_PLACEMENT_RETRIES; ++attempt) {
		const Vector3 pos = computeArenaBoundarySpawnPos(context);
		if (!isHazardPositionClear(context, pos, rad)) {
			continue;
		}
		const Vector3 inward = (center - pos) + (randomUnitVector3() * 50.0f);
		outPos = pos;
		outDir = Vector3Normalize(inward);
		return true;
	}
	return false;
}

static void spawnSingleHazard(GameContext &context, const float rad) {
	Vector3 pos = Vector3Zeros;
	Vector3 dir = Vector3Zeros;
	if (!tryPickHazardPlacement(context, rad, pos, dir)) {
		return;
	}
	spawnAsteroid(context, pos, dir, rad);
}

static int countDynamicAsteroids(const GameContext &context) {
	int count = 0;
	const auto dynamicView = context.registry.view<identity::tag::Asteroid>(entt::exclude<identity::tag::StaticObstacle>);
	for ([[maybe_unused]] const auto entity : dynamicView) {
		count++;
	}
	return count;
}

void systems::AsteroidRespawn::update(GameContext &context, [[maybe_unused]] float dt)
{
	const auto staticView = context.registry.view<identity::tag::StaticObstacle>();
	if (staticView.begin() == staticView.end()) {
		spawnMapAsteroids(context);
	}
	const int dynamicCount = countDynamicAsteroids(context);
	const int targetHazards = context.config.getInt("units.asteroid.maxCount", DEFAULT_TARGET_HAZARDS);
	if (dynamicCount >= targetHazards) {
		return;
	}
	const float minRad = context.config.getFloat("units.asteroid.radiusMin", 7.5f);
	const float maxRad = context.config.getFloat("units.asteroid.radiusMax", 15.0f);
	const int needed = targetHazards - dynamicCount;
	for (int i = 0; i < needed; ++i) {
		const float factor = static_cast<float>(GetRandomValue(0, 100)) / 100.0f;
		const float rad = minRad + factor * (maxRad - minRad);
		spawnSingleHazard(context, rad);
	}
}