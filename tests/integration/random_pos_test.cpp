#include "catch2/catch_amalgamated.hpp"
#include "utils/game_utils.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/identity.hpp"
#include "components/faction.hpp"
#include <vector>

namespace {
	void ensureHeadlessWindow() {
		if (!IsWindowReady()) {
			SetConfigFlags(FLAG_WINDOW_HIDDEN);
			InitWindow(64, 64, "headless_test");
		}
	}
}

TEST_CASE("randomPosInBoxOffThreats generates points strictly inside bounding box", "[integration][spawn]") {
	const Vector3 boxMin{-500.0f, -100.0f, 600.0f};
	const Vector3 boxMax{500.0f, 100.0f, 1000.0f};
	const std::vector<Vector3> threats{Vector3{0.0f, 0.0f, 700.0f}};
	const float combatDist = 1000.0f;

	for (int i = 0; i < 50; ++i) {
		const Vector3 pos = game_utils::randomPosInBoxOffThreats(boxMin, boxMax, threats, combatDist);
		CHECK(pos.x >= boxMin.x);
		CHECK(pos.x <= boxMax.x);
		CHECK(pos.y >= boxMin.y);
		CHECK(pos.y <= boxMax.y);
		CHECK(pos.z >= boxMin.z);
		CHECK(pos.z <= boxMax.z);
	}
}

TEST_CASE("randomPosInBoxOffThreats handles empty threats list directly", "[integration][spawn]") {
	const Vector3 boxMin{-100.0f, -50.0f, -100.0f};
	const Vector3 boxMax{100.0f, 50.0f, 100.0f};
	const std::vector<Vector3> noThreats;

	const Vector3 pos = game_utils::randomPosInBoxOffThreats(boxMin, boxMax, noThreats, 500.0f);
	CHECK(pos.x >= boxMin.x);
	CHECK(pos.x <= boxMax.x);
	CHECK(pos.y >= boxMin.y);
	CHECK(pos.y <= boxMax.y);
	CHECK(pos.z >= boxMin.z);
	CHECK(pos.z <= boxMax.z);
}

TEST_CASE("randomPosInBoxOffThreats falls back to furthest candidate without boundary clamping", "[integration][spawn]") {
	// Tiny box where every point is closer than safeDist (400.0f)
	const Vector3 boxMin{0.0f, 0.0f, 0.0f};
	const Vector3 boxMax{50.0f, 50.0f, 50.0f};
	const std::vector<Vector3> threats{Vector3{25.0f, 25.0f, 25.0f}};
	const float combatDist = 1000.0f; // safeDist = 400.0f, impossible in 50-unit box

	const Vector3 pos = game_utils::randomPosInBoxOffThreats(boxMin, boxMax, threats, combatDist);
	CHECK(pos.x >= boxMin.x);
	CHECK(pos.x <= boxMax.x);
	CHECK(pos.y >= boxMin.y);
	CHECK(pos.y <= boxMax.y);
	CHECK(pos.z >= boxMin.z);
	CHECK(pos.z <= boxMax.z);
}

TEST_CASE("getFactionSpawnPoint aligns vertically with asteroid corridor", "[integration][spawn]") {
	ensureHeadlessWindow();

	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2500.0f, 2500.0f, 2500.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};
	context.config.COMBAT_DIST = 1750;

	const float halfArena = 1250.0f;
	const float expectedMaxX = 0.8f * halfArena + 0.01f;
	const float expectedMaxY = 0.2f * halfArena + 0.01f;

	for (int i = 0; i < 20; ++i) {
		const Vector3 redPos = game_utils::getFactionSpawnPoint(context, faction::Faction{faction::FAC_RED});
		CHECK(redPos.x >= -expectedMaxX);
		CHECK(redPos.x <= expectedMaxX);
		CHECK(redPos.y >= -expectedMaxY);
		CHECK(redPos.y <= expectedMaxY);
		CHECK(redPos.z >= 0.5f * halfArena - 0.01f);
		CHECK(redPos.z <= 0.9f * halfArena + 0.01f);
	}

	for (int i = 0; i < 20; ++i) {
		const Vector3 bluePos = game_utils::getFactionSpawnPoint(context, faction::Faction{faction::FAC_BLUE});
		CHECK(bluePos.x >= -expectedMaxX);
		CHECK(bluePos.x <= expectedMaxX);
		CHECK(bluePos.y >= -expectedMaxY);
		CHECK(bluePos.y <= expectedMaxY);
		CHECK(bluePos.z <= -0.5f * halfArena + 0.01f);
		CHECK(bluePos.z >= -0.9f * halfArena - 0.01f);
	}
}

TEST_CASE("randomPosInBox with seed is 100% deterministic", "[integration][spawn]") {
	const Vector3 boxMin{-200.0f, -100.0f, 500.0f};
	const Vector3 boxMax{200.0f, 100.0f, 900.0f};

	const Vector3 p1 = game_utils::randomPosInBox(boxMin, boxMax, 42);
	const Vector3 p2 = game_utils::randomPosInBox(boxMin, boxMax, 42);
	const Vector3 p3 = game_utils::randomPosInBox(boxMin, boxMax, 999);

	CHECK(p1.x == p2.x);
	CHECK(p1.y == p2.y);
	CHECK(p1.z == p2.z);

	CHECK((p1.x != p3.x || p1.y != p3.y || p1.z != p3.z));

	CHECK(p1.x >= boxMin.x);
	CHECK(p1.x <= boxMax.x);
	CHECK(p1.y >= boxMin.y);
	CHECK(p1.y <= boxMax.y);
	CHECK(p1.z >= boxMin.z);
	CHECK(p1.z <= boxMax.z);
}

