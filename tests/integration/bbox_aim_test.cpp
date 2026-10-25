#include "catch2/catch_amalgamated.hpp"
#include "utils/bbox_aim_utils.hpp"
#include "raymath.h"

namespace {
void ensureHeadlessWindow() {
	if (!IsWindowReady()) {
		SetConfigFlags(FLAG_WINDOW_HIDDEN);
		InitWindow(64, 64, "headless_test");
	}
}
} // namespace

TEST_CASE("calculateBBoxAimIntersection returns isInside true when forward vector intersects box", "[integration][bbox_aim]") {
	ensureHeadlessWindow();
	const BoundingBox box{
		Vector3{-100.0f, -50.0f, 500.0f},
		Vector3{100.0f, 50.0f, 700.0f}
	};
	const Vector3 shipPos{0.0f, 0.0f, 0.0f};
	const Vector3 shipFwd{0.0f, 0.0f, 1.0f};

	const auto result = utils::geometry::calculateBBoxAimIntersection(shipPos, shipFwd, box);
	CHECK(result.isInside);
	CHECK(result.angleToEdgeDeg == Catch::Approx(0.0f).margin(0.001f));
	CHECK(result.clampedDirection.x == Catch::Approx(0.0f).margin(0.001f));
	CHECK(result.clampedDirection.y == Catch::Approx(0.0f).margin(0.001f));
	CHECK(result.clampedDirection.z == Catch::Approx(1.0f).margin(0.001f));
}

TEST_CASE("calculateBBoxAimIntersection clamps face-on view to rectangular silhouette edges", "[integration][bbox_aim]") {
	ensureHeadlessWindow();
	const BoundingBox box{
		Vector3{-100.0f, -50.0f, 500.0f},
		Vector3{100.0f, 50.0f, 700.0f}
	};
	const Vector3 shipPos{0.0f, 0.0f, 0.0f};
	// Aim too far to the right (X = 300 at Z = 500)
	const Vector3 shipFwd = Vector3Normalize(Vector3{300.0f, 0.0f, 500.0f});

	const auto result = utils::geometry::calculateBBoxAimIntersection(shipPos, shipFwd, box);
	CHECK_FALSE(result.isInside);
	CHECK(result.angleToEdgeDeg > 0.0f);

	// Clamped direction MUST hit the box
	const Ray ray{shipPos, result.clampedDirection};
	const RayCollision col = GetRayCollisionBox(ray, box);
	CHECK(col.hit);
	CHECK((result.closestEdgeStart.x == Catch::Approx(100.0f).margin(0.01f) ||
	       result.closestEdgeEnd.x == Catch::Approx(100.0f).margin(0.01f)));
}

TEST_CASE("calculateBBoxAimIntersection clamps diagonal view to diamond silhouette edges", "[integration][bbox_aim]") {
	ensureHeadlessWindow();
	const BoundingBox box{
		Vector3{-100.0f, -50.0f, 500.0f},
		Vector3{100.0f, 50.0f, 700.0f}
	};
	// Positioned at diagonal corner: +X, +Y, -Z are all visible
	const Vector3 shipPos{300.0f, 200.0f, 0.0f};

	// Aiming past the corner of the diamond
	const Vector3 shipFwd = Vector3Normalize(Vector3{1.0f, 1.0f, 0.5f});

	const auto result = utils::geometry::calculateBBoxAimIntersection(shipPos, shipFwd, box);
	CHECK_FALSE(result.isInside);
	CHECK(result.angleToEdgeDeg > 0.0f);

	// Clamped direction MUST hit the box
	const Ray ray{shipPos, result.clampedDirection};
	const RayCollision col = GetRayCollisionBox(ray, box);
	CHECK(col.hit);
}

TEST_CASE("calculateBBoxAimIntersection guards inside-box ship position", "[integration][bbox_aim]") {
	ensureHeadlessWindow();
	const BoundingBox box{
		Vector3{-100.0f, -50.0f, 500.0f},
		Vector3{100.0f, 50.0f, 700.0f}
	};
	const Vector3 insideShipPos{0.0f, 0.0f, 600.0f};
	const Vector3 shipFwd{1.0f, 0.0f, 0.0f};

	const auto result = utils::geometry::calculateBBoxAimIntersection(insideShipPos, shipFwd, box);
	CHECK(result.isInside);
	CHECK(result.angleToEdgeDeg == Catch::Approx(0.0f).margin(0.001f));
	CHECK(result.clampedDirection.x == Catch::Approx(1.0f).margin(0.001f));
}
