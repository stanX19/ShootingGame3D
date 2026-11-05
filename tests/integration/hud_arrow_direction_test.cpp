#include "catch2/catch_amalgamated.hpp"
#include "utils/draw_utils.hpp"
#include "components/combat.hpp"
#include "entt/entt.hpp"
#include <cmath>

TEST_CASE("HudArrow: Cardinal directions relative to camera looking down -Z", "[integration][hud][arrow]") {
	Camera3D camera{};
	camera.position = Vector3{0.0f, 0.0f, 0.0f};
	camera.target = Vector3{0.0f, 0.0f, -10.0f};
	camera.up = Vector3{0.0f, 1.0f, 0.0f};
	camera.fovy = 45.0f;
	camera.projection = CAMERA_PERSPECTIVE;

	SECTION("Target directly to the right (+X)") {
		const Vector3 targetPos = Vector3{100.0f, 0.0f, -10.0f};
		const Vector2 dir = draw_utils::getOffscreenIndicatorDirection(targetPos, camera);
		CHECK(dir.x == Catch::Approx(1.0f).margin(0.01f));
		CHECK(dir.y == Catch::Approx(0.0f).margin(0.01f));
	}

	SECTION("Target directly to the left (-X)") {
		const Vector3 targetPos = Vector3{-100.0f, 0.0f, -10.0f};
		const Vector2 dir = draw_utils::getOffscreenIndicatorDirection(targetPos, camera);
		CHECK(dir.x == Catch::Approx(-1.0f).margin(0.01f));
		CHECK(dir.y == Catch::Approx(0.0f).margin(0.01f));
	}

	SECTION("Target directly above points to screen top (negative Y)") {
		const Vector3 targetPos = Vector3{0.0f, 100.0f, -10.0f};
		const Vector2 dir = draw_utils::getOffscreenIndicatorDirection(targetPos, camera);
		CHECK(dir.x == Catch::Approx(0.0f).margin(0.01f));
		CHECK(dir.y == Catch::Approx(-1.0f).margin(0.01f));
	}

	SECTION("Target directly below points to screen bottom (positive Y)") {
		const Vector3 targetPos = Vector3{0.0f, -100.0f, -10.0f};
		const Vector2 dir = draw_utils::getOffscreenIndicatorDirection(targetPos, camera);
		CHECK(dir.x == Catch::Approx(0.0f).margin(0.01f));
		CHECK(dir.y == Catch::Approx(1.0f).margin(0.01f));
	}
}

TEST_CASE("HudArrow: Cardinal directions relative to camera looking down +Z", "[integration][hud][arrow]") {
	Camera3D camera{};
	camera.position = Vector3{0.0f, 0.0f, 0.0f};
	camera.target = Vector3{0.0f, 0.0f, 10.0f};
	camera.up = Vector3{0.0f, 1.0f, 0.0f};
	camera.fovy = 45.0f;
	camera.projection = CAMERA_PERSPECTIVE;

	SECTION("Target directly to the right (-X when facing +Z)") {
		const Vector3 targetPos = Vector3{-100.0f, 0.0f, 10.0f};
		const Vector2 dir = draw_utils::getOffscreenIndicatorDirection(targetPos, camera);
		CHECK(dir.x == Catch::Approx(1.0f).margin(0.01f));
		CHECK(dir.y == Catch::Approx(0.0f).margin(0.01f));
	}

	SECTION("Target directly to the left (+X when facing +Z)") {
		const Vector3 targetPos = Vector3{100.0f, 0.0f, 10.0f};
		const Vector2 dir = draw_utils::getOffscreenIndicatorDirection(targetPos, camera);
		CHECK(dir.x == Catch::Approx(-1.0f).margin(0.01f));
		CHECK(dir.y == Catch::Approx(0.0f).margin(0.01f));
	}
}

TEST_CASE("HudArrow: Behind targets point in intuitive steering direction", "[integration][hud][arrow]") {
	Camera3D camera{};
	camera.position = Vector3{0.0f, 0.0f, 0.0f};
	camera.target = Vector3{0.0f, 0.0f, -10.0f};
	camera.up = Vector3{0.0f, 1.0f, 0.0f};
	camera.fovy = 45.0f;
	camera.projection = CAMERA_PERSPECTIVE;

	SECTION("Target behind, right and above points top-right") {
		const Vector3 targetPos = Vector3{50.0f, 50.0f, 100.0f};
		const Vector2 dir = draw_utils::getOffscreenIndicatorDirection(targetPos, camera);
		CHECK(dir.x > 0.0f);
		CHECK(dir.y < 0.0f);
		CHECK(dir.x == Catch::Approx(std::sqrt(0.5f)).margin(0.01f));
		CHECK(dir.y == Catch::Approx(-std::sqrt(0.5f)).margin(0.01f));
	}

	SECTION("Target behind, left and below points bottom-left") {
		const Vector3 targetPos = Vector3{-50.0f, -50.0f, 100.0f};
		const Vector2 dir = draw_utils::getOffscreenIndicatorDirection(targetPos, camera);
		CHECK(dir.x < 0.0f);
		CHECK(dir.y > 0.0f);
		CHECK(dir.x == Catch::Approx(-std::sqrt(0.5f)).margin(0.01f));
		CHECK(dir.y == Catch::Approx(std::sqrt(0.5f)).margin(0.01f));
	}
}

TEST_CASE("HudArrow: 360-degree continuity across camera Z boundary", "[integration][hud][arrow]") {
	Camera3D camera{};
	camera.position = Vector3{0.0f, 0.0f, 0.0f};
	camera.target = Vector3{0.0f, 0.0f, -10.0f};
	camera.up = Vector3{0.0f, 1.0f, 0.0f};
	camera.fovy = 45.0f;
	camera.projection = CAMERA_PERSPECTIVE;

	// Traverse Z from behind (+50) through boundary (0) to in-front (-50)
	for (float z = 50.0f; z >= -50.0f; z -= 10.0f) {
		const Vector3 targetPos = Vector3{30.0f, 30.0f, z};
		const Vector2 dir = draw_utils::getOffscreenIndicatorDirection(targetPos, camera);
		CHECK(dir.x == Catch::Approx(std::sqrt(0.5f)).margin(0.001f));
		CHECK(dir.y == Catch::Approx(-std::sqrt(0.5f)).margin(0.001f));
	}
}

TEST_CASE("HudArrow: NoHudArrow tag filtering", "[integration][hud][arrow]") {
	entt::registry registry;
	const entt::entity flare = registry.create();
	const entt::entity enemy = registry.create();

	registry.emplace<combat::tag::Targetable>(flare);
	registry.emplace<combat::tag::NoHudArrow>(flare);

	registry.emplace<combat::tag::Targetable>(enemy);

	CHECK(registry.all_of<combat::tag::Targetable>(flare));
	CHECK(registry.all_of<combat::tag::NoHudArrow>(flare));

	CHECK(registry.all_of<combat::tag::Targetable>(enemy));
	CHECK(!registry.all_of<combat::tag::NoHudArrow>(enemy));
}
