#include <algorithm>
#include <filesystem>
#include <vector>

#include "rlgl.h"
#include "entities.hpp"
#include "utils.hpp"

namespace {
	const char *const DEFAULT_SKYBOX_PATH = "assets/Models/space/inside_galaxy_skybox_hdri_360_panorama.glb";
	const char *const SKYBOX_DIR = "assets/Models/skybox";

	bool isSupportedSkyboxModel(const std::filesystem::path &path) {
		const std::string ext = path.extension().string();
		return ext == ".obj" || ext == ".glb";
	}

	std::string pickRandomSkyboxModel(const std::string &dirPath) {
		if (!std::filesystem::exists(dirPath) || !std::filesystem::is_directory(dirPath)) {
			return DEFAULT_SKYBOX_PATH;
		}
		std::vector<std::string> candidates;
		for (const auto &entry : std::filesystem::directory_iterator(dirPath)) {
			if (entry.is_regular_file() && isSupportedSkyboxModel(entry.path())) {
				candidates.push_back(entry.path().string());
				continue;
			}
			if (!entry.is_directory()) {
				continue;
			}
			for (const auto &sub : std::filesystem::directory_iterator(entry.path())) {
				if (sub.is_regular_file() && isSupportedSkyboxModel(sub.path())) {
					candidates.push_back(sub.path().string());
				}
			}
		}
		if (candidates.empty()) {
			return DEFAULT_SKYBOX_PATH;
		}
		std::sort(candidates.begin(), candidates.end());
		const int pick = GetRandomValue(0, static_cast<int>(candidates.size()) - 1);
		return candidates[static_cast<std::size_t>(pick)];
	}
}


void spawnSunAndStars(GameContext &context, int numStars) {
	entt::entity sun2 = context.registry.create();
	const float sunMaxSize = 5000.0f;
	const float arenaRadius = Vector3Length(context.config.arena.bounds.getHalfExtents());
	physics::Position pos = {context.config.arena.bounds.getCenter() + randomUnitVector3() * (arenaRadius * 1.414f + sunMaxSize * 3.0f)};
	t_model_id sunModel = context.modelManager.loadModel("assets/Models/sun/sun.glb");
	// t_model_id sunModel = context.modelManager.createSphere(128, 128);
	float rad = GetRandomValue(sunMaxSize * 0.75f, sunMaxSize);

	context.registry.emplace<physics::Position>(sun2, pos);
	context.registry.emplace<render::RenderBody>(sun2, render::RenderBody{
		sunModel, SKYBLUE, rad,	Vector3Zeros,
		QuaternionFromVector3ToVector3(Vector3UnitX, Vector3Normalize(pos.value))
	});
	context.registry.emplace<render::Glowing>(sun2, render::Glowing{SKYBLUE, rad * 0.25f, 1.8f});
	context.registry.emplace<render::tag::LightSource>(sun2);
	
	// stars
	// t_model_id starsModel = context.modelManager.createSphere();

	// for (int i = 0; i < numStars; i++) {
	// 	entt::entity entity = context.registry.create();

	// 	context.registry.emplace<physics::Position>(entity, randomUnitVector3() * arenaRadius * 5.0f);
	// 	context.registry.emplace<render::RenderBody>(entity, starsModel, WHITE, (GetRandomValue(15, 25) * arenaRadius / 4000.0f));
	// }
	(void)numStars;

	// space
	const std::string skyboxPath = pickRandomSkyboxModel(SKYBOX_DIR);
	t_model_id spaceModel = context.modelManager.loadModel(skyboxPath);
	Model &model = context.modelManager.getModel(spaceModel);
	const unsigned int defaultTexId = rlGetTextureIdDefault();
	if (model.materialCount > 1
		&& model.materials != nullptr
		&& model.materials[0].maps != nullptr
		&& model.materials[1].maps != nullptr
		&& model.materials[0].maps[MATERIAL_MAP_ALBEDO].texture.id == defaultTexId
		&& model.materials[1].maps[MATERIAL_MAP_EMISSION].texture.id > 0
		&& model.materials[1].maps[MATERIAL_MAP_EMISSION].texture.id != defaultTexId) {
		context.modelManager.prepareModelTexture(spaceModel, MATERIAL_MAP_EMISSION);
		const Texture2D emissionTex = model.materials[1].maps[MATERIAL_MAP_EMISSION].texture;
		model.materials[0].maps[MATERIAL_MAP_ALBEDO].texture = emissionTex;
		model.materials[0].maps[MATERIAL_MAP_ALBEDO].color = WHITE;
		model.materials[1].maps[MATERIAL_MAP_ALBEDO].texture = emissionTex;
		model.materials[1].maps[MATERIAL_MAP_ALBEDO].color = WHITE;
	}
	for (int i = 0; i < model.materialCount; ++i) {
		if (model.materials[i].maps == nullptr) {
			continue;
		}
		Texture2D &albedoTex = model.materials[i].maps[MATERIAL_MAP_ALBEDO].texture;
		if (albedoTex.id > 0 && albedoTex.id != defaultTexId) {
			SetTextureWrap(albedoTex, TEXTURE_WRAP_REPEAT);
		}
	}

	entt::entity space = context.registry.create();
	context.registry.emplace<physics::Position>(space);
	context.registry.emplace<render::RenderBody>(space, render::RenderBody{spaceModel, ColorAlpha(WHITE, 1.0f), 100.0f, Vector3Zeros, randomRotation()});
	context.registry.emplace<render::tag::SkyBox>(space);
}