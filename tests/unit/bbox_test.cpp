#include "catch2/catch_amalgamated.hpp"
#include "geometry/bbox.hpp"

TEST_CASE("geometry::BBox basic dimensions and center calculation", "[unit][geometry][bbox]")
{
	const geometry::BBox box{{-10.0f, -20.0f, -30.0f}, {10.0f, 20.0f, 30.0f}};

	const Vector3 center = box.getCenter();
	CHECK(center.x == Catch::Approx(0.0f));
	CHECK(center.y == Catch::Approx(0.0f));
	CHECK(center.z == Catch::Approx(0.0f));

	const Vector3 size = box.getSize();
	CHECK(size.x == Catch::Approx(20.0f));
	CHECK(size.y == Catch::Approx(40.0f));
	CHECK(size.z == Catch::Approx(60.0f));

	const Vector3 halfExtents = box.getHalfExtents();
	CHECK(halfExtents.x == Catch::Approx(10.0f));
	CHECK(halfExtents.y == Catch::Approx(20.0f));
	CHECK(halfExtents.z == Catch::Approx(30.0f));
}

TEST_CASE("geometry::BBox fromCenterSize constructs matching min and max", "[unit][geometry][bbox]")
{
	const Vector3 center{100.0f, 200.0f, -50.0f};
	const Vector3 size{50.0f, 60.0f, 70.0f};
	const geometry::BBox box = geometry::BBox::fromCenterSize(center, size);

	CHECK(box.min.x == Catch::Approx(75.0f));
	CHECK(box.min.y == Catch::Approx(170.0f));
	CHECK(box.min.z == Catch::Approx(-85.0f));

	CHECK(box.max.x == Catch::Approx(125.0f));
	CHECK(box.max.y == Catch::Approx(230.0f));
	CHECK(box.max.z == Catch::Approx(-15.0f));

	const Vector3 computedCenter = box.getCenter();
	CHECK(computedCenter.x == Catch::Approx(center.x));
	CHECK(computedCenter.y == Catch::Approx(center.y));
	CHECK(computedCenter.z == Catch::Approx(center.z));
}

TEST_CASE("geometry::BBox contains and clamp operations", "[unit][geometry][bbox]")
{
	const geometry::BBox box{{-50.0f, -50.0f, -50.0f}, {50.0f, 50.0f, 50.0f}};

	CHECK(box.contains(Vector3{0.0f, 0.0f, 0.0f}));
	CHECK(box.contains(Vector3{50.0f, -50.0f, 10.0f}));
	CHECK_FALSE(box.contains(Vector3{50.1f, 0.0f, 0.0f}));
	CHECK_FALSE(box.contains(Vector3{0.0f, -51.0f, 0.0f}));

	const Vector3 outside{100.0f, -80.0f, 25.0f};
	const Vector3 clamped = box.clamp(outside);
	CHECK(clamped.x == Catch::Approx(50.0f));
	CHECK(clamped.y == Catch::Approx(-50.0f));
	CHECK(clamped.z == Catch::Approx(25.0f));
}

TEST_CASE("geometry::BBox expanded creates larger boundary", "[unit][geometry][bbox]")
{
	const geometry::BBox box{{-10.0f, -10.0f, -10.0f}, {10.0f, 10.0f, 10.0f}};
	const geometry::BBox expanded = box.expanded(5.0f);

	CHECK(expanded.min.x == Catch::Approx(-15.0f));
	CHECK(expanded.min.y == Catch::Approx(-15.0f));
	CHECK(expanded.min.z == Catch::Approx(-15.0f));

	CHECK(expanded.max.x == Catch::Approx(15.0f));
	CHECK(expanded.max.y == Catch::Approx(15.0f));
	CHECK(expanded.max.z == Catch::Approx(15.0f));
}

TEST_CASE("geometry::BBox raylib conversion roundtrip", "[unit][geometry][bbox]")
{
	const geometry::BBox original{{-100.0f, -200.0f, -300.0f}, {100.0f, 200.0f, 300.0f}};
	const BoundingBox rlBox = original.toRaylib();
	const geometry::BBox converted = geometry::BBox::fromRaylib(rlBox);

	CHECK(converted.min.x == Catch::Approx(original.min.x));
	CHECK(converted.min.y == Catch::Approx(original.min.y));
	CHECK(converted.min.z == Catch::Approx(original.min.z));
	CHECK(converted.max.x == Catch::Approx(original.max.x));
	CHECK(converted.max.y == Catch::Approx(original.max.y));
	CHECK(converted.max.z == Catch::Approx(original.max.z));
}
