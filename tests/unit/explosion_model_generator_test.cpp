#include "catch2/catch_amalgamated.hpp"

#include <cmath>
#include <stdexcept>
#include "gen_model/explosion_generator.hpp"

namespace {
	float pointRadius(const gen_model::gen_types::Point3 &p) {
		return std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
	}
}

TEST_CASE("explosion generator produces deterministic composite sphere cluster", "[unit][gen_model]") {
	gen_model::explosion::Settings settings;
	settings.rings = 6;
	settings.slices = 8;

	const auto asset1 = gen_model::explosion::generate(settings);
	const auto asset2 = gen_model::explosion::generate(settings);

	REQUIRE_FALSE(asset1.mesh.positions.empty());
	REQUIRE(asset1.mesh.positions.size() == asset2.mesh.positions.size());
	REQUIRE(asset1.mesh.triangles.size() == asset2.mesh.triangles.size());
	REQUIRE(asset1.mesh.positions == asset2.mesh.positions);
	REQUIRE(asset1.mesh.normals == asset2.mesh.normals);
	REQUIRE(asset1.mesh.triangles == asset2.mesh.triangles);

	// Invariant: Nominal unit radius must not exceed 1.0f
	float maxRadius = 0.0f;
	for (const auto &p : asset1.mesh.positions) {
		const float r = pointRadius(p);
		maxRadius = std::max(maxRadius, r);
	}
	REQUIRE(maxRadius <= 1.0001f);
	REQUIRE(maxRadius >= 0.9990f);

	// Invariant: Indices must all be valid
	const int posCount = static_cast<int>(asset1.mesh.positions.size());
	for (const auto &tri : asset1.mesh.triangles) {
		for (int i = 0; i < 3; ++i) {
			CHECK(tri.positionIndices[i] >= 0);
			CHECK(tri.positionIndices[i] < posCount);
		}
	}
}

TEST_CASE("explosion generator rejects invalid parameters", "[unit][gen_model]") {
	gen_model::explosion::Settings badSettings;
	badSettings.rings = 1;
	CHECK_THROWS_AS(gen_model::explosion::generate(badSettings), std::invalid_argument);

	badSettings.rings = 6;
	badSettings.coreRadius = -1.0f;
	CHECK_THROWS_AS(gen_model::explosion::generate(badSettings), std::invalid_argument);

	badSettings.coreRadius = 0.7f;
	badSettings.minSubRadius = -0.5f;
	CHECK_THROWS_AS(gen_model::explosion::generate(badSettings), std::invalid_argument);

	badSettings.minSubRadius = 0.5f;
	badSettings.maxSubRadius = 0.2f;
	CHECK_THROWS_AS(gen_model::explosion::generate(badSettings), std::invalid_argument);
}
