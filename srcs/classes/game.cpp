#include "game.hpp"
#include "engine.hpp" // For EngineState
#include "shoot_3d.hpp"
#include "entities/spaceship_factory.hpp"

Game::Game(GameContext &context) 
    : m_context(context), 
      m_renderer(context), 
      m_hudRenderer(context.mainCamera, context) 
{}

Game::~Game() {}

void Game::reset() {
    m_context.registry.clear();
    weapon::utils::setUpRegistry(m_context);
    event::utils::hookAllListeners(m_context);

    // Preload spaceship archetypes and collision models
    for (const auto &unitId : m_context.config.units().ids()) {
        const auto &def = m_context.config.units().get(unitId);
        spaceship::factory::getModelAndMounts(m_context.config, m_context.modelManager, m_context.collisionBodyManager, def.spaceshipReference, 1.0f);
    }
    m_context.soundManager.loadSound(m_context.config, "sounds.collisionAlert", sound::NONE);
    m_context.soundManager.loadSound(m_context.config, "sounds.missileAlert", sound::NONE);
    m_context.soundManager.loadSound(m_context.config, "sounds.warning", sound::NONE);

    // Preload asteroid model and collision mesh
    const std::string asteroidPath = m_context.config.getString("units.asteroid.modelPath", "assets/Models/asteroid/asteroid_big.obj");
    const t_model_id asteroidModel = m_context.modelManager.loadModel(asteroidPath);
    m_context.collisionBodyManager.loadCollisionModel(m_context, asteroidModel);

    // Preload all turret models
    const std::string defaultTurret = m_context.config.getString("turrets.default", "assets/Models/turrets/basic_shooter/turret_basic_shooter.obj");
    m_context.modelManager.loadModel(defaultTurret);
    const auto turretSection = m_context.config.getSection("turrets.turrets");
    if (turretSection.is_object()) {
        for (const auto &[id, turretDef] : turretSection.items()) {
            if (turretDef.contains("modelPath") && turretDef["modelPath"].is_string()) {
                m_context.modelManager.loadModel(turretDef["modelPath"].get<std::string>());
            }
        }
    }

    // Preload shield model
    m_context.modelManager.loadModel("assets/Models/shield/spherical_hex_force_field.glb", 0.01f);

    // Preload explosion model
    m_context.modelManager.createExplosion();

    spawnPlayer(m_context);
    spawnSunAndStars(m_context);
    SetMousePosition(GetScreenWidth() / 2, GetScreenHeight() / 2);
    m_context.factions.clear();
    m_context.hudManager.reset();
    
    m_context.mainCamera.position = Vector3{ 0.0f, 1.0f, 4.0f };
    m_context.mainCamera.target = Vector3{ 0.0f, 0.0f, 0.0f };
    m_context.mainCamera.up = Vector3{ 0.0f, 1.0f, 0.0f };
    m_context.mainCamera.fovy = 45.0f;
    m_context.mainCamera.projection = CAMERA_PERSPECTIVE;

    m_context.soundManager.playImmediate(m_context.config, "sounds.gameStart", 0.25f);
}

EngineState Game::run() {
    m_context.soundManager.playMusic();
    EngineState nextState = EngineState::GAME;

    while (!WindowShouldClose() && nextState == EngineState::GAME) {
        float dt = GetFrameTime();
        m_context.gameTime += dt;
        m_context.soundManager.updateMusic();

        // --- Update systems ---
        m_systemPlayerMoveControl.update(m_context, dt);
        m_systemPlayerRespawn.update(m_context, dt);
        m_systemAiFindTarget.update(m_context, dt);
        m_systemAiMoveControl.update(m_context, dt);
        m_systemAiShootControl.update(m_context, dt);
        m_systemProcessMoveRequest.update(m_context, dt);

        m_systemAmmoReload.update(m_context, dt);
        m_systemBulletTargetAim.update(m_context, dt);
        m_systemWeaponParentControlAim.update(m_context, dt);
        m_systemWeaponParentControlShoot.update(m_context, dt);
        m_systemPlayerShootControl.update(m_context, dt);  // override parent control shoot
        m_systemWeaponUpdateCooldown.update(m_context, dt);
        m_systemWeaponUpdateCanFire.update(m_context, dt);
        m_systemWeaponUpdateCharged.update(m_context, dt);
        m_systemWeaponShoot.update(m_context, dt);
        m_systemWeaponUpdateFireStatus.update(m_context, dt);

        m_systemEntityMovement.update(m_context, dt);
        m_systemEntityAnchor.update(m_context, dt);
        m_systemEntityTransformation.update(m_context, dt);
        m_systemSyncModelRotation.update(m_context, dt);
        m_systemUpdateTrails.update(m_context, dt);
        
        m_systemDetectEntityCollision.update(m_context, dt);
        m_context.dispatcher.update();
        m_context.soundManager.update(m_context.mainCamera);
        m_systemSoundSfx.update(m_context, dt);

        m_systemEnergyShield.update(m_context, dt);
        m_systemCameraFollowPlayer.update(m_context, dt);
        m_systemHudWarning.update(m_context, dt);
        m_context.hudManager.setObservedEntity(m_context.currentPlayer);
        m_context.hudManager.update(dt, m_context);
        BeginDrawing();
        m_renderer.render(dt, m_context.hudManager.getRenderingCamera());
        m_hudRenderer.renderAll(dt);
        EndDrawing();

        m_systemUnitSpawn.update(m_context, dt);
        m_systemAsteroidRespawn.update(m_context, dt);
        m_systemEntityAnchorRelease.update(m_context, dt);
        m_systemEntityLifetime.update(m_context, dt);
        m_systemCleanOutOfBound.update(m_context, dt);
        m_systemDelayedDamage.update(m_context, dt);
        m_systemHpCleanup.update(m_context, dt);
        m_systemHpRegen.update(m_context, dt);

        inputControls(dt, nextState);
    }

    m_context.soundManager.stopMusic();   
    return nextState;
}

void Game::inputControls([[maybe_unused]] float dt, EngineState &nextState) {
    if (IsKeyPressed(KEY_ESCAPE)) {
        nextState = EngineState::MENU;
        return;
    }
    if (IsKeyPressed(KEY_R)) {
        reset();
    }
    if (IsKeyPressed(KEY_DELETE) && m_context.registry.valid(m_context.currentPlayer)) {
        m_context.registry.emplace<combat::DelayedDamage>(m_context.currentPlayer, combat::DelayedDamage{0.0f, 100000000.0f});
    }
    if (IsKeyPressed(KEY_C)) {
        SetMousePosition(GetScreenWidth() / 2, GetScreenHeight() / 2);
    }
}
