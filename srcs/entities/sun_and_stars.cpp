#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <vector>

#include "entities.hpp"
#include "utils.hpp"

namespace {
	const char *const SKYBOX_DIR = "assets/Models/skybox";

	bool isSupportedSkyboxModel(const std::filesystem::path &path) {
		const std::string ext = path.extension().string();
		return ext == ".obj" || ext == ".glb";
	}

	std::string pickRandomSkyboxModel(const std::string &dirPath) {
		if (!std::filesystem::exists(dirPath) || !std::filesystem::is_directory(dirPath)) {
			throw std::runtime_error("Skybox directory does not exist: " + dirPath);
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
			throw std::runtime_error("No skybox model found in directory: " + dirPath);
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
	const t_model_id spaceModel = context.modelManager.loadModel(skyboxPath);
	entt::entity space = context.registry.create();
	context.registry.emplace<physics::Position>(space);
	context.registry.emplace<render::RenderBody>(space, render::RenderBody{spaceModel, ColorAlpha(WHITE, 1.0f), 100.0f, Vector3Zeros, randomRotation()});
	context.registry.emplace<render::tag::SkyBox>(space);
}