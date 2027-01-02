#include "utils/preload_utils.hpp"
#include "entities/spaceship_factory.hpp"

void preload_utils::preloadAllGameAssets(GameContext &context)
{
	// 1. Preload ship models, collision proxies, and alert sounds
	for (const auto &unitId : context.config.units().ids()) {
		const auto &def = context.config.units().get(unitId);
		spaceship::factory::getModelAndMounts(
			context.config,
			context.modelManager,
			context.collisionBodyManager,
			def.spaceshipReference,
			1.0f
		);
	}
	context.soundManager.loadSound(context.config, "sounds.collisionAlert", sound::NONE);
	context.soundManager.loadSound(context.config, "sounds.missileAlert", sound::NONE);
	context.soundManager.loadSound(context.config, "sounds.warning", sound::NONE);

	// 2. Preload asteroid model and collision mesh
	const std::string asteroidPath = context.config.getString(
		"units.asteroid.modelPath",
		"assets/Models/asteroid/asteroid_big.obj"
	);
	const t_model_id asteroidModel = context.modelManager.loadModel(asteroidPath);
	context.collisionBodyManager.loadCollisionModel(context, asteroidModel);

	// 3. Preload all turret models
	const std::string defaultTurret = context.config.getString(
		"turrets.default",
		"assets/Models/turrets/basic_shooter/turret_basic_shooter.obj"
	);
	context.modelManager.loadModel(defaultTurret);
	const auto turretSection = context.config.getSection("turrets.turrets");
	if (turretSection.is_object()) {
		for (const auto &[id, turretDef] : turretSection.items()) {
			if (turretDef.contains("modelPath") && turretDef["modelPath"].is_string()) {
				context.modelManager.loadModel(turretDef["modelPath"].get<std::string>());
			}
		}
	}

	// 4. Preload shield model
	context.modelManager.loadModel("assets/Models/shield/spherical_hex_force_field.glb", 0.01f);

	// 5. Preload explosion model
	const std::string explosionPath = context.config.getString(
		"models.explosion",
		"assets/Models/explosion/explosion.obj"
	);
	context.modelManager.loadModel(explosionPath);
}
