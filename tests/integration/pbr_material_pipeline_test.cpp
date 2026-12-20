#include "catch2/catch_amalgamated.hpp"
#include "model_manager.hpp"
#include "scripts/gen_model/asset_writer.hpp"
#include "scripts/gen_model/spaceship_config.hpp"
#include "scripts/gen_model/spaceship_generator.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

struct TempAssetDirectory {
	std::filesystem::path path;

	TempAssetDirectory() {
		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		path = std::filesystem::temp_directory_path() / ("sg3d_pbr_pipeline_" + std::to_string(stamp));
		std::filesystem::create_directories(path);
	}

	~TempAssetDirectory() {
		std::error_code error;
		std::filesystem::remove_all(path, error);
	}
};

static void ensureHeadlessWindow() {
	if (IsWindowReady())
		return;
	SetConfigFlags(FLAG_WINDOW_HIDDEN);
	InitWindow(64, 64, "headless_test");
}

static gen_model::spaceship::Settings reducedShipSettings() {
	const auto catalog = gen_model::spaceship::loadCatalog("assets/config/spaceships.json");
	gen_model::spaceship::Settings reduced = catalog.at(0);
	reduced.textureWidth = 32;
	reduced.textureHeight = 32;
	return reduced;
}

TEST_CASE("spaceship writer emits separate PBR PNGs without overloading map_Ks", "[integration][pbr]")
{
	const TempAssetDirectory tempDir;
	const auto generated = gen_model::spaceship::generate(reducedShipSettings());
	gen_model::writeSpaceshipAssets(generated.asset, tempDir.path, "ship_with_pbr");

	REQUIRE(std::filesystem::exists(tempDir.path / "ship_with_pbr_metalness.png"));
	REQUIRE(std::filesystem::exists(tempDir.path / "ship_with_pbr_roughness.png"));
	REQUIRE(std::filesystem::exists(tempDir.path / "ship_with_pbr_ao.png"));

	std::ifstream mtlFile(tempDir.path / "ship_with_pbr.mtl");
	std::stringstream mtlBuf;
	mtlBuf << mtlFile.rdbuf();
	CHECK(mtlBuf.str().find("map_Ks") == std::string::npos);

	gen_model::gen_types::AssetData withoutPbr = generated.asset;
	withoutPbr.metalnessMap = {};
	withoutPbr.roughnessMap = {};
	withoutPbr.aoMap = {};
	gen_model::writeSpaceshipAssets(withoutPbr, tempDir.path, "ship_without_pbr");
	CHECK(!std::filesystem::exists(tempDir.path / "ship_without_pbr_metalness.png"));
	CHECK(!std::filesystem::exists(tempDir.path / "ship_without_pbr_roughness.png"));
	CHECK(!std::filesystem::exists(tempDir.path / "ship_without_pbr_ao.png"));
}

TEST_CASE("ModelManager loads OBJ PBR companion slots and ignores legacy RGB map_Ks", "[integration][pbr]")
{
	ensureHeadlessWindow();
	const TempAssetDirectory tempDir;
	const auto generated = gen_model::spaceship::generate(reducedShipSettings());
	gen_model::writeSpaceshipAssets(generated.asset, tempDir.path, "ship_pbr");

	ModelManager manager;
	const t_model_id pbrId = manager.loadModel((tempDir.path / "ship_pbr.obj").string());
	REQUIRE(manager.allowsStandardMetalness(pbrId));
	const Model& pbrModel = manager.getModel(pbrId);
	REQUIRE(pbrModel.materialCount > 0);
	const Material& pbrMat = pbrModel.materials[0];
	REQUIRE(pbrMat.maps[MATERIAL_MAP_METALNESS].texture.id > 0);
	REQUIRE(pbrMat.maps[MATERIAL_MAP_ROUGHNESS].texture.id > 0);
	REQUIRE(pbrMat.maps[MATERIAL_MAP_OCCLUSION].texture.id > 0);
	CHECK(pbrMat.maps[MATERIAL_MAP_METALNESS].value == Catch::Approx(1.0f));
	CHECK(pbrMat.maps[MATERIAL_MAP_ROUGHNESS].value == Catch::Approx(1.0f));

	gen_model::gen_types::AssetData legacyAsset = generated.asset;
	legacyAsset.metalnessMap = {};
	legacyAsset.roughnessMap = {};
	legacyAsset.aoMap = {};
	gen_model::writeSpaceshipAssets(legacyAsset, tempDir.path, "ship_legacy_ks");
	std::ofstream legacyMtl(tempDir.path / "ship_legacy_ks.mtl", std::ios::app);
	legacyMtl << "map_Ks ship_legacy_ks.png\n";
	legacyMtl.close();

	const t_model_id legacyId = manager.loadModel((tempDir.path / "ship_legacy_ks.obj").string());
	CHECK(!manager.allowsStandardMetalness(legacyId));
	const Model& legacyModel = manager.getModel(legacyId);
	REQUIRE(legacyModel.materialCount > 0);
	CHECK(legacyModel.materials[0].maps[MATERIAL_MAP_ROUGHNESS].texture.id == 0);
	CHECK(legacyModel.materials[0].maps[MATERIAL_MAP_OCCLUSION].texture.id == 0);
}
