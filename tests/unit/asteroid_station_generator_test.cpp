#include "catch2/catch_amalgamated.hpp"
#include "gen_model/asteroid_station.hpp"
#include "gen_model/asteroid_station_mesh.hpp"
#include "gen_model/spaceship_topology.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>

static gen_model::asteroid::station::Settings reducedStationSettings() {
	auto settings = gen_model::asteroid::station::settings();
	settings.textureWidth = 128;
	settings.textureHeight = 64;
	return settings;
}

TEST_CASE("Station generation is deterministic across geometry and all material maps", "[unit][gen_model][station]") {
	const auto settings = reducedStationSettings();
	const auto first = gen_model::asteroid::station::generate(settings);
	const auto second = gen_model::asteroid::station::generate(settings);
	CHECK(first.asset.mesh.positions == second.asset.mesh.positions);
	CHECK(first.asset.mesh.normals == second.asset.mesh.normals);
	CHECK(first.asset.mesh.texcoords == second.asset.mesh.texcoords);
	CHECK(first.asset.mesh.triangles == second.asset.mesh.triangles);
	CHECK(first.asset.texture.rgba == second.asset.texture.rgba);
	CHECK(first.asset.normalMap.rgba == second.asset.normalMap.rgba);
	CHECK(first.asset.emissionMap.rgba == second.asset.emissionMap.rgba);
	CHECK(first.mainRoute == second.mainRoute);
	CHECK(first.sideRoute == second.sideRoute);
}

TEST_CASE("Station geometry is closed, centered, and bounded by the nominal unit sphere", "[unit][gen_model][station]") {
	const auto station = gen_model::asteroid::station::generate(reducedStationSettings());
	const auto& mesh = station.asset.mesh;
	REQUIRE_FALSE(mesh.positions.empty());
	gen_model::gen_types::Point3 minimum = mesh.positions.front();
	gen_model::gen_types::Point3 maximum = minimum;
	float maximumRadius = 0.0f;
	for (const auto point : mesh.positions) {
		REQUIRE(std::isfinite(point.x));
		REQUIRE(std::isfinite(point.y));
		REQUIRE(std::isfinite(point.z));
		minimum = {std::min(minimum.x, point.x), std::min(minimum.y, point.y), std::min(minimum.z, point.z)};
		maximum = {std::max(maximum.x, point.x), std::max(maximum.y, point.y), std::max(maximum.z, point.z)};
		maximumRadius = std::max(maximumRadius, std::sqrt(gen_model::gen_types::dot(point, point)));
	}
	CHECK(maximumRadius == Catch::Approx(1.0f).margin(0.000001f));
	CHECK(minimum.x + maximum.x == Catch::Approx(0.0f).margin(0.000001f));
	CHECK(minimum.y + maximum.y == Catch::Approx(0.0f).margin(0.000001f));
	CHECK(minimum.z + maximum.z == Catch::Approx(0.0f).margin(0.000001f));
	CHECK(mesh.triangles.size() < 8000);
	CHECK(gen_model::spaceship::topology::auditClosedOrientedMesh(mesh).closedAndOriented());
	CHECK(gen_model::spaceship::topology::auditCoplanarZFighting(mesh).clean());
	for (const auto normal : mesh.normals)
		CHECK(gen_model::gen_types::dot(normal, normal) == Catch::Approx(1.0f).margin(0.00001f));
}

static std::optional<std::size_t> firstFloorTriangle(
	const gen_model::gen_types::MeshData& mesh, const gen_model::gen_types::Point3 origin
) {
	const gen_model::gen_types::Point3 down{0.0f, -1.0f, 0.0f};
	std::optional<std::size_t> nearest;
	float nearestDistance = 10.0f;
	for (std::size_t index = 0; index < mesh.triangles.size(); ++index) {
		const auto& triangle = mesh.triangles[index];
		const auto a = mesh.positions[triangle.positionIndices[0]];
		const auto edgeA = mesh.positions[triangle.positionIndices[1]] - a;
		const auto edgeB = mesh.positions[triangle.positionIndices[2]] - a;
		const auto perpendicular = gen_model::gen_types::cross(down, edgeB);
		const float determinant = gen_model::gen_types::dot(edgeA, perpendicular);
		if (std::abs(determinant) < 0.0000001f)
			continue;
		const auto offset = origin - a;
		const float u = gen_model::gen_types::dot(offset, perpendicular) / determinant;
		const auto crossOffset = gen_model::gen_types::cross(offset, edgeA);
		const float v = gen_model::gen_types::dot(down, crossOffset) / determinant;
		const float distance = gen_model::gen_types::dot(edgeB, crossOffset) / determinant;
		if (u < -0.00001f || v < -0.00001f || u + v > 1.00001f || distance < 0.0f || distance >= nearestDistance)
			continue;
		nearest = index;
		nearestDistance = distance;
	}
	return nearest;
}

static void requireLinedFloorRow(
	const gen_model::asteroid::station::Result& station, const gen_model::gen_types::Point3 center
) {
	for (const float side : {-0.5f, 0.0f, 0.5f}) {
		const auto origin = center + gen_model::gen_types::Point3{station.mainClearance * side, 0.0f, 0.0f};
		const auto floor = firstFloorTriangle(station.asset.mesh, origin);
		REQUIRE(floor.has_value());
		const auto& triangle = station.asset.mesh.triangles[*floor];
		INFO("floor origin " << origin.x << "," << origin.y << "," << origin.z << " triangle " << *floor);
		CHECK(station.asset.mesh.texcoords[triangle.texcoordIndices[0]].y < 0.5f);
		CHECK(station.asset.mesh.normals[triangle.normalIndices[0]].y > 0.0f);
	}
}

static void requireLinedEntranceFloor(
	const gen_model::asteroid::station::Result& station, const float direction
) {
	const auto center = (station.mainRoute[0] + station.mainRoute[1]) * 0.5f;
	const auto transit = station.mainRoute[1] - station.mainRoute[0];
	for (const float fraction : {0.15f, 0.20f, 0.25f, 0.30f})
		requireLinedFloorRow(station, center + transit * (fraction * direction));
}

TEST_CASE("Both entrance thresholds connect the manufactured floor without an exposed gap", "[unit][gen_model][station][threshold]") {
	const auto station = gen_model::asteroid::station::generate(reducedStationSettings());
	requireLinedEntranceFloor(station, -1.0f);
	requireLinedEntranceFloor(station, 1.0f);
}

static std::uint8_t emissionAt(
	const gen_model::gen_types::TextureData& texture,
	const gen_model::asteroid::station::detail::Surface surface
) {
	const auto uv = gen_model::asteroid::station::detail::atlasUv(surface, {0.5f, 0.5f});
	const int x = std::clamp(static_cast<int>(uv.x * texture.width), 0, texture.width - 1);
	const int y = std::clamp(static_cast<int>((1.0f - uv.y) * texture.height), 0, texture.height - 1);
	return texture.rgba[(static_cast<std::size_t>(y) * texture.width + x) * 4];
}

TEST_CASE("Station emission marks entrance and dock strips while rock and steel stay dark", "[unit][gen_model][station]") {
	const auto settings = reducedStationSettings();
	const auto station = gen_model::asteroid::station::generate(settings);
	const auto& emission = station.asset.emissionMap;
	REQUIRE(emission.width == settings.textureWidth);
	REQUIRE(emission.height == settings.textureHeight);
	REQUIRE(emission.rgba.size() == static_cast<std::size_t>(emission.width) * emission.height * 4);
	CHECK(emissionAt(emission, gen_model::asteroid::station::detail::Surface::Rock) == 0);
	CHECK(emissionAt(emission, gen_model::asteroid::station::detail::Surface::Structure) == 0);
	CHECK(emissionAt(emission, gen_model::asteroid::station::detail::Surface::DarkMetal) == 0);
	CHECK(emissionAt(emission, gen_model::asteroid::station::detail::Surface::OrangeLight) > 0);
	CHECK(emissionAt(emission, gen_model::asteroid::station::detail::Surface::BlueLight) > 0);
	CHECK(station.asset.texture.rgba.size() == emission.rgba.size());
	CHECK(station.asset.normalMap.rgba.size() == emission.rgba.size());
	CHECK(station.mainClearance > station.sideClearance);
	CHECK(station.sideClearance > 0.0f);
}

TEST_CASE("Station generation rejects unsupported texture dimensions", "[unit][gen_model][station]") {
	auto settings = reducedStationSettings();
	settings.textureWidth = 8;
	CHECK_THROWS_AS(gen_model::asteroid::station::generate(settings), std::invalid_argument);
	settings = reducedStationSettings();
	settings.textureHeight = 65;
	CHECK_THROWS_AS(gen_model::asteroid::station::generate(settings), std::invalid_argument);
	settings = reducedStationSettings();
	settings.textureHeight = 8192;
	CHECK_THROWS_AS(gen_model::asteroid::station::generate(settings), std::invalid_argument);
}
