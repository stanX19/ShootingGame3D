#include "catch2/catch_amalgamated.hpp"
#include "collision_algorithm.hpp"
#include "collision_body_manager.hpp"
#include "scripts/gen_model/asteroid_station.hpp"
#include "scripts/gen_model/asset_writer.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <stdexcept>

struct StationNavigationFixture {
	std::filesystem::path directory;
	gen_model::asteroid::station::Result result;
	CollisionBodyManager manager;
	t_collision_mesh_id meshID;

	StationNavigationFixture() {
		auto settings = gen_model::asteroid::station::settings();
		settings.textureWidth = 128;
		settings.textureHeight = 64;
		result = gen_model::asteroid::station::generate(settings);
		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		directory = std::filesystem::temp_directory_path() / ("shooting_game_station_" + std::to_string(stamp));
		gen_model::writeAsteroidAssets(result.asset, directory, "station");
		meshID = manager.loadCollisionModel(directory / "station.obj");
	}

	~StationNavigationFixture() {
		std::error_code error;
		std::filesystem::remove_all(directory, error);
	}
};

static Vector3 worldPoint(
	const gen_model::gen_types::Point3 point, const CollisionMeshInstance& instance
) {
	const Vector3 local{point.x * instance.scale.x, point.y * instance.scale.y, point.z * instance.scale.z};
	return instance.currentPosition + Vector3RotateByQuaternion(local, instance.rotation);
}

static void requireClearRoute(
	const CollisionModel& mesh, const CollisionMeshInstance& instance,
	const std::span<const gen_model::gen_types::Point3> route, const float radius
) {
	for (std::size_t index = 1; index < route.size(); ++index) {
		const Vector3 first = worldPoint(route[index - 1], instance);
		const Vector3 last = worldPoint(route[index], instance);
		INFO("segment " << index << " radius " << radius << " from " << first.x << "," << first.y << "," << first.z << " to " << last.x << "," << last.y << "," << last.z);
		const auto hit = sweepSphereAgainstMesh(mesh, instance, first, last - first, radius, {0.0f, 1.0f});
		if (hit.has_value()) {
			const Vector3 contact = Vector3RotateByQuaternion(hit->contactPoint - instance.currentPosition, QuaternionInvert(instance.rotation)) / instance.scale.x;
			INFO("contact " << contact.x << "," << contact.y << "," << contact.z << " at " << hit->collisionDt);
			CHECK_FALSE(hit.has_value());
		}
		CHECK_FALSE(sweepSphereAgainstMesh(mesh, instance, last, first - last, radius, {0.0f, 1.0f}).has_value());
	}
}

TEST_CASE("Serialized station permits both flight routes after scale and rotation", "[integration][collision][station]") {
	const StationNavigationFixture fixture;
	const CollisionModel& mesh = fixture.manager.getCollisionModel(fixture.meshID);
	REQUIRE_FALSE(mesh.bvh.empty());
	for (const float scale : {1.0f, 400.0f, 450.0f}) {
		const CollisionMeshInstance instance{
			{31.0f, -17.0f, 9.0f}, {31.0f, -17.0f, 9.0f}, {0.0f, 0.0f, 0.0f},
			{scale, scale, scale}, QuaternionFromAxisAngle(Vector3Normalize({1.0f, 2.0f, 3.0f}), 0.47f)
		};
		requireClearRoute(mesh, instance, fixture.result.mainRoute, fixture.result.mainClearance * scale);
		requireClearRoute(mesh, instance, fixture.result.sideRoute, fixture.result.sideClearance * scale);
	}
	const CollisionMeshInstance identity{
		Vector3Zeros, Vector3Zeros, Vector3Zeros, Vector3{1.0f, 1.0f, 1.0f}, QuaternionIdentity()
	};
	const CollisionTriangle& wall = mesh.triangles.front();
	const Vector3 wallPoint = (wall.a + wall.b + wall.c) / 3.0f;
	CHECK(sweepSphereAgainstMesh(mesh, identity, wallPoint, Vector3Zeros, 0.001f, {0.0f, 1.0f}).has_value());
}

static std::string readStationMaterial(const std::filesystem::path& path) {
	std::ifstream input(path);
	REQUIRE(input.good());
	return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

TEST_CASE("Station export preserves emission references without changing ordinary asset materials", "[integration][gen_model][station]") {
	StationNavigationFixture fixture;
	const std::string stationMaterial = readStationMaterial(fixture.directory / "station.mtl");
	REQUIRE(stationMaterial.find("map_Ke station_emission.png") != std::string::npos);
	CHECK(std::filesystem::file_size(fixture.directory / "station_emission.png") > 0);
	auto plain = fixture.result.asset;
	plain.emissionMap = {};
	gen_model::writeAsteroidAssets(plain, fixture.directory, "plain");
	CHECK(readStationMaterial(fixture.directory / "plain.mtl").find("map_Ke") == std::string::npos);
	CHECK_FALSE(std::filesystem::exists(fixture.directory / "plain_emission.png"));
	fixture.result.asset.emissionMap.width += 1;
	CHECK_THROWS_AS(gen_model::writeAsteroidAssets(fixture.result.asset, fixture.directory, "invalid"),
		std::invalid_argument);
	CHECK_FALSE(std::filesystem::exists(fixture.directory / "invalid.obj"));
}
