#include "catch2/catch_amalgamated.hpp"

#include <cmath>
#include <stdexcept>
#include "gen_model/skybox_features.hpp"
#include "gen_model/skybox_generator.hpp"
#include "gen_model/skybox_noise.hpp"

namespace {
	float pointRadius(gen_model::gen_types::Point3 point) {
		return std::sqrt(point.x * point.x + point.y * point.y + point.z * point.z);
	}
}

TEST_CASE("skybox generator builds unit-sphere dome with inward normals", "[unit][gen_model][skybox]") {
	const auto mesh = gen_model::skybox::buildUnitSphereMesh(16, 32);

	REQUIRE(mesh.positions.size() == 17u * 33u);
	REQUIRE(mesh.texcoords.size() == mesh.positions.size());
	REQUIRE(mesh.normals.size() == mesh.positions.size());
	REQUIRE_FALSE(mesh.triangles.empty());

	for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
		const auto p = mesh.positions[i];
		const auto n = mesh.normals[i];
		CHECK(pointRadius(p) == Catch::Approx(1.0f).margin(1e-4f));
		CHECK(gen_model::gen_types::dot(p, n) == Catch::Approx(-1.0f).margin(1e-4f));
		CHECK(mesh.texcoords[i].x >= 0.0f);
		CHECK(mesh.texcoords[i].x <= 1.0f);
		CHECK(mesh.texcoords[i].y >= 0.0f);
		CHECK(mesh.texcoords[i].y <= 1.0f);
	}

	const int vertCount = static_cast<int>(mesh.positions.size());
	for (const auto& tri : mesh.triangles) {
		for (int c = 0; c < 3; ++c) {
			CHECK(tri.positionIndices[c] >= 0);
			CHECK(tri.positionIndices[c] < vertCount);
			CHECK(tri.texcoordIndices[c] == tri.positionIndices[c]);
			CHECK(tri.normalIndices[c] == tri.positionIndices[c]);
		}
		CHECK(tri.positionIndices[0] != tri.positionIndices[1]);
		CHECK(tri.positionIndices[1] != tri.positionIndices[2]);
		CHECK(tri.positionIndices[0] != tri.positionIndices[2]);
	}
}

TEST_CASE("schwarzschild LUT matches finite-radius strong-field monotonic curve", "[unit][gen_model][skybox]") {
	const auto lut = gen_model::skybox::buildSchwarzschildLut(13.5f, 7.0f, 256);

	REQUIRE(lut.xGrid.size() == 256u);
	REQUIRE(lut.deltaGrid.size() == 256u);
	CHECK(lut.alphaCrit == Catch::Approx(0.1936583f).margin(1e-5f));
	CHECK(lut.deltaGrid.front() > lut.deltaGrid.back());
	CHECK(lut.deltaGrid.front() == Catch::Approx(3.6415927f).margin(1e-4f));
	CHECK(lut.deltaGrid.back() == Catch::Approx(0.2486133f).margin(1e-4f));

	for (std::size_t i = 1; i < lut.deltaGrid.size(); ++i) {
		CHECK(lut.xGrid[i] > lut.xGrid[i - 1]);
		CHECK(lut.deltaGrid[i] >= 0.0f);
		CHECK(lut.deltaGrid[i] <= 3.642f);
		if (lut.xGrid[i] <= 5.5f) {
			CHECK(lut.deltaGrid[i] <= lut.deltaGrid[i - 1] + 1e-4f);
		}
	}
}

TEST_CASE("skybox generator is deterministic and seamless at u=0/1", "[unit][gen_model][skybox]") {
	auto presetA = gen_model::skybox::buildPreset(546777u, 0, gen_model::skybox::Archetype::MilkyWay);
	auto presetB = gen_model::skybox::buildPreset(546777u, 0, gen_model::skybox::Archetype::MilkyWay);
	presetA.starsDust = 400;
	presetA.starsMid = 80;
	presetA.starsBright = 12;
	presetB.starsDust = 400;
	presetB.starsMid = 80;
	presetB.starsBright = 12;
	gen_model::skybox::Settings settings;
	settings.width = 64;
	settings.height = 32;
	settings.sphereRings = 8;
	settings.sphereSectors = 16;

	const auto outA = gen_model::skybox::generateSkyboxData(presetA, settings);
	const auto outB = gen_model::skybox::generateSkyboxData(presetB, settings);

	REQUIRE(outA.asset.texture.channels == 3);
	REQUIRE(outA.asset.texture.rgba.size() == static_cast<std::size_t>(settings.width * settings.height * 3));
	REQUIRE(outA.asset.texture.rgba == outB.asset.texture.rgba);
	REQUIRE(outA.asset.mesh.positions == outB.asset.mesh.positions);

	// At 64x32, 48 OB clusters saturate pixels with >2 stars/px, so compare wrap seam
	// against the adjacent interior column delta to prove zero u=0/1 discontinuity.
	double adjSum = 0.0;
	for (int y = 0; y < settings.height; ++y) {
		const std::size_t c0 = static_cast<std::size_t>(y * settings.width) * 3U;
		const std::size_t c1 = c0 + 3U;
		for (std::size_t ch = 0; ch < 3U; ++ch) {
			adjSum += std::abs(static_cast<double>(outA.asset.texture.rgba[c0 + ch])
				- static_cast<double>(outA.asset.texture.rgba[c1 + ch]));
		}
	}
	const float adjDiff = static_cast<float>(adjSum / static_cast<double>(settings.height * 3));
	CHECK(outA.audit.seamDiff <= adjDiff * 2.0f + 2.8f);
}

TEST_CASE("skybox generator rejects invalid dimensions", "[unit][gen_model][skybox]") {
	const auto preset = gen_model::skybox::buildPreset(42u, 0, gen_model::skybox::Archetype::NebulaPillars);
	gen_model::skybox::Settings badSettings;
	badSettings.width = 0;
	badSettings.height = 32;
	CHECK_THROWS_AS(gen_model::skybox::generateSkyboxData(preset, badSettings), std::invalid_argument);
}
