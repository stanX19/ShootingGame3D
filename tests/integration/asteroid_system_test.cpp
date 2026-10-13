#include "catch2/catch_amalgamated.hpp"
#include "game_context.hpp"
#include "entities.hpp"
#include "systems.hpp"
#include "components/identity.hpp"
#include "components/physics.hpp"
#include "components/lifetime.hpp"
#include "components/collision.hpp"
#include <cmath>
#include <vector>

namespace {
	void ensureHeadlessWindow() {
		if (!IsWindowReady()) {
			SetConfigFlags(FLAG_WINDOW_HIDDEN);
			InitWindow(64, 64, "headless_test");
		}
	}
}

TEST_CASE("Static asteroid has Asteroid tag, no velocity, DisappearBound, and cubic mass scaling", "[integration][asteroid]") {
	ensureHeadlessWindow();

	GameContext context;
	const Vector3 pos = {100.0f, 0.0f, 200.0f};
	const float rad = 100.0f;

	const entt::entity asteroid = spawnStaticAsteroid(
		context, pos, rad, "assets/Models/asteroid/asteroid_big.obj", 50.0f
	);
	REQUIRE(context.registry.valid(asteroid));
	CHECK(context.registry.all_of<identity::tag::Asteroid>(asteroid));
	CHECK(context.registry.all_of<identity::tag::StaticObstacle>(asteroid));
	CHECK(context.registry.all_of<physics::tag::Static>(asteroid));
	CHECK(context.registry.all_of<collision::CollisionBody>(asteroid));
	CHECK(context.registry.all_of<physics::Position>(asteroid));
	CHECK_FALSE(context.registry.any_of<physics::Velocity>(asteroid));
	CHECK(context.registry.all_of<physics::Mass>(asteroid));
	CHECK(context.registry.all_of<lifetime::DisappearBound>(asteroid));

	// Mass at radius 100 must be exactly 10^8
	const auto& mass = context.registry.get<physics::Mass>(asteroid);
	CHECK(mass.value == Catch::Approx(100000000.0f).epsilon(0.01f));
}

TEST_CASE("spawnMapAsteroids strictly enforces pairwise non-overlap and surface clearance", "[integration][asteroid]") {
	ensureHeadlessWindow();

	const std::vector<uint32_t> testSeeds = {1, 2, 5, 13, 21, 42, 77, 99, 123, 777, 1337, 2024, 9999};
	for (const uint32_t seed : testSeeds) {
		GameContext context;
		spawnMapAsteroids(context, seed);

		const auto asteroidView = context.registry.view<identity::tag::Asteroid, physics::Position, collision::CollisionBody>();
		REQUIRE(asteroidView.begin() != asteroidView.end());

		struct RockData {
			Vector3 pos;
			float rad;
		};
		std::vector<RockData> rocks;
		rocks.reserve(40);

		for (const auto entity : asteroidView) {
			const auto &pos = asteroidView.get<physics::Position>(entity).value;
			const float rad = asteroidView.get<collision::CollisionBody>(entity).radius;
			rocks.push_back(RockData{pos, rad});
		}

		int overlapCount = 0;
		for (size_t i = 0; i < rocks.size(); ++i) {
			for (size_t j = i + 1; j < rocks.size(); ++j) {
				const float dist = Vector3Distance(rocks[i].pos, rocks[j].pos);
				const float requiredMinDist = rocks[i].rad + rocks[j].rad + 20.0f;
				if (dist < requiredMinDist) {
					overlapCount++;
				}
			}
		}
		CHECK(overlapCount == 0);
	}
}

TEST_CASE("spawnMapAsteroids respects arena distribution and origin clearance bounds", "[integration][asteroid]") {
	ensureHeadlessWindow();

	GameContext context;
	spawnMapAsteroids(context, 1234);

	auto asteroidView = context.registry.view<identity::tag::Asteroid>();
	REQUIRE(asteroidView.size() >= 10);

	int positiveX = 0;
	int negativeX = 0;
	int positiveZ = 0;
	int negativeZ = 0;

	for (auto entity : asteroidView) {
		const auto& pos = context.registry.get<physics::Position>(entity).value;
		const float rad = context.registry.get<collision::CollisionBody>(entity).radius;

		// 1. Origin clearance to protect player spawn
		CHECK(Vector3Length(pos) >= 200.0f);

		// 2. Engagement corridor bounds between faction departure zones
		CHECK(std::abs(pos.z) <= 550.0f);
		CHECK(std::abs(pos.x) <= 1000.0f);
		CHECK(std::abs(pos.y) <= 300.0f);

		// 3. Minimum radius sanity check
		CHECK(rad > 0.0f);

		if (pos.x > 0.0f) positiveX++;
		if (pos.x < 0.0f) negativeX++;
		if (pos.z > 0.0f) positiveZ++;
		if (pos.z < 0.0f) negativeZ++;
	}

	// Distribution check: asteroids must span both positive and negative sectors
	CHECK(positiveX > 0);
	CHECK(negativeX > 0);
	CHECK(positiveZ > 0);
	CHECK(negativeZ > 0);
}

TEST_CASE("spawnMapAsteroids spawns diverse size tiers within category budgets", "[integration][asteroid]") {
	ensureHeadlessWindow();

	GameContext context;
	spawnMapAsteroids(context, 777);

	auto asteroidView = context.registry.view<identity::tag::Asteroid>();
	REQUIRE(asteroidView.size() > 0);

	float minObservedRad = 1e9f;
	float maxObservedRad = 0.0f;

	for (auto entity : asteroidView) {
		const float rad = context.registry.get<collision::CollisionBody>(entity).radius;
		CHECK(rad > 0.0f);
		minObservedRad = std::min(minObservedRad, rad);
		maxObservedRad = std::max(maxObservedRad, rad);
	}

	// Behavioral invariant: procedural generator produces diverse asteroid sizes, not uniform mono-size
	CHECK(maxObservedRad > minObservedRad * 1.5f);
}

TEST_CASE("spawnMapAsteroids with seed is 100% deterministic", "[integration][asteroid]") {
	ensureHeadlessWindow();

	GameContext contextA;
	GameContext contextB;
	GameContext contextC;

	spawnMapAsteroids(contextA, 1337);
	spawnMapAsteroids(contextB, 1337);
	spawnMapAsteroids(contextC, 9999);

	auto viewA = contextA.registry.view<identity::tag::Asteroid>();
	auto viewB = contextB.registry.view<identity::tag::Asteroid>();
	auto viewC = contextC.registry.view<identity::tag::Asteroid>();

	REQUIRE(viewA.size() > 0);
	REQUIRE(viewA.size() == viewB.size());

	auto itA = viewA.begin();
	auto itB = viewB.begin();
	for (; itA != viewA.end() && itB != viewB.end(); ++itA, ++itB) {
		const auto& posA = contextA.registry.get<physics::Position>(*itA);
		const auto& posB = contextB.registry.get<physics::Position>(*itB);
		const auto& colA = contextA.registry.get<collision::CollisionBody>(*itA);
		const auto& colB = contextB.registry.get<collision::CollisionBody>(*itB);

		CHECK(posA.value.x == Catch::Approx(posB.value.x));
		CHECK(posA.value.y == Catch::Approx(posB.value.y));
		CHECK(posA.value.z == Catch::Approx(posB.value.z));
		CHECK(colA.radius == Catch::Approx(colB.radius));
	}

	// Different seed should not produce identical layout
	bool differFromC = false;
	auto itC = viewC.begin();
	if (itC != viewC.end()) {
		const auto& posA = contextA.registry.get<physics::Position>(*viewA.begin());
		const auto& posC = contextC.registry.get<physics::Position>(*itC);
		if (std::abs(posA.value.x - posC.value.x) > 1.0f || std::abs(posA.value.z - posC.value.z) > 1.0f) {
			differFromC = true;
		}
	}
	CHECK(differFromC);
}

TEST_CASE("AsteroidRespawn system does the math and spawns extra flying hazards into shared pool", "[integration][asteroid]") {
	ensureHeadlessWindow();

	GameContext context;
	systems::AsteroidRespawn sys;

	// Populate map asteroids first
	spawnMapAsteroids(context, 100);
	const auto staticView = context.registry.view<identity::tag::StaticObstacle>();
	REQUIRE(staticView.begin() != staticView.end());
	const auto dynamicBefore = context.registry.view<identity::tag::Asteroid>(entt::exclude<identity::tag::StaticObstacle>);
	CHECK(dynamicBefore.begin() == dynamicBefore.end());

	// Update respawn system to spawn extra flying hazard asteroids into the shared pool
	sys.update(context, 0.016f);

	const auto dynamicAfter = context.registry.view<identity::tag::Asteroid>(entt::exclude<identity::tag::StaticObstacle>);
	CHECK(dynamicAfter.begin() != dynamicAfter.end());

	// Verify flying hazard asteroids respect configured radius bounds and have velocity
	const float minRad = context.config.getFloat("units.asteroid.radiusMin", 7.5f);
	const float maxRad = context.config.getFloat("units.asteroid.radiusMax", 15.0f);
	for (const auto entity : dynamicAfter) {
		const auto& vel = context.registry.get<physics::Velocity>(entity);
		CHECK(Vector3Length(vel.value) > 10.0f);
		const auto& col = context.registry.get<collision::CollisionBody>(entity);
		CHECK(col.radius >= minRad);
		CHECK(col.radius <= maxRad);
	}
}

TEST_CASE("AsteroidRespawn dynamic flying hazards do not spawn overlapping static terrain", "[integration][asteroid]") {
	ensureHeadlessWindow();

	GameContext context;
	spawnMapAsteroids(context, 100);

	const auto staticView = context.registry.view<identity::tag::StaticObstacle, physics::Position, collision::CollisionBody>();
	struct RockInfo {
		Vector3 pos;
		float rad;
	};
	std::vector<RockInfo> staticRocks;
	for (const auto entity : staticView) {
		const auto &pos = staticView.get<physics::Position>(entity).value;
		const float rad = staticView.get<collision::CollisionBody>(entity).radius;
		staticRocks.push_back(RockInfo{pos, rad});
	}

	systems::AsteroidRespawn respawnSystem;
	respawnSystem.update(context, 0.016f);

	int overlapWithStaticTerrain = 0;
	const auto dynamicHazards = context.registry.view<identity::tag::Asteroid, physics::Position, collision::CollisionBody>(entt::exclude<identity::tag::StaticObstacle>);
	std::vector<RockInfo> spawnedHazards;
	for (const auto entity : dynamicHazards) {
		const auto &hazardPos = dynamicHazards.get<physics::Position>(entity).value;
		const float hazardRad = dynamicHazards.get<collision::CollisionBody>(entity).radius;
		spawnedHazards.push_back(RockInfo{hazardPos, hazardRad});
		for (const auto &staticRock : staticRocks) {
			const float dist = Vector3Distance(hazardPos, staticRock.pos);
			if (dist < hazardRad + staticRock.rad) {
				overlapWithStaticTerrain++;
			}
		}
	}
	CHECK(overlapWithStaticTerrain == 0);

	// Pairwise check among all spawned dynamic hazards in the wave
	int hazardPairwiseOverlap = 0;
	for (size_t i = 0; i < spawnedHazards.size(); ++i) {
		for (size_t j = i + 1; j < spawnedHazards.size(); ++j) {
			const float dist = Vector3Distance(spawnedHazards[i].pos, spawnedHazards[j].pos);
			if (dist < spawnedHazards[i].rad + spawnedHazards[j].rad) {
				hazardPairwiseOverlap++;
			}
		}
	}
	CHECK(hazardPairwiseOverlap == 0);
}

