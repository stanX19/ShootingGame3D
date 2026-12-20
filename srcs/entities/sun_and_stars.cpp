#include "entities.hpp"
#include "utils.hpp"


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
	t_model_id spaceModel = context.modelManager.loadModel("assets/Models/space/inside_galaxy_skybox_hdri_360_panorama.glb");
	context.modelManager.prepareModelTexture(spaceModel, MATERIAL_MAP_EMISSION);
	Model &model = context.modelManager.getModel(spaceModel);
	model.materials[0].maps[MATERIAL_MAP_ALBEDO].texture = model.materials[1].maps[MATERIAL_MAP_EMISSION].texture;
	model.materials[0].maps[MATERIAL_MAP_ALBEDO].color = WHITE;
	model.materials[1].maps[MATERIAL_MAP_ALBEDO].texture = model.materials[1].maps[MATERIAL_MAP_EMISSION].texture;
	model.materials[1].maps[MATERIAL_MAP_ALBEDO].color = WHITE;

	entt::entity space = context.registry.create();
	context.registry.emplace<physics::Position>(space);
	context.registry.emplace<render::RenderBody>(space, render::RenderBody{spaceModel, ColorAlpha(WHITE, 0.5), 100.0f, Vector3Zeros, randomRotation()});
	context.registry.emplace<render::tag::SkyBox>(space);
}