#include "game.hpp"
#include "engine.hpp" // For EngineState
#include "shoot_3d.hpp"
#include "utils/preload_utils.hpp"

Game::Game(GameContext &context) 
    : m_context(context), 
      m_renderer(context), 
      m_hudRenderer(context.mainCamera, context) 
{}

Game::~Game() {}

void Game::handleAutopilotToggle() {
    if (m_context.match.isOver() || !IsKeyPressed(KEY_P)) {
        return;
    }
    match::Pilot *localPilot = m_context.match.findLocalHumanPilot();
    if (localPilot == nullptr) {
        return;
    }
    const match::ControlMode nextMode = (localPilot->controlMode == match::ControlMode::HUMAN)
        ? match::ControlMode::AI
        : match::ControlMode::HUMAN;
    m_context.match.setPilotControlMode(m_context.registry, localPilot->id, nextMode);
    if (nextMode == match::ControlMode::AI) {
        m_context.hudManager.addToastTopNotif("AUTOPILOT ENGAGED [P]", ToastPriority::HIGH, ORANGE);
        return;
    }
    m_context.hudManager.addToastTopNotif("MANUAL CONTROL [P]", ToastPriority::HIGH, SKYBLUE);
}

void Game::reset() {
    m_context.registry.clear();
    weapon::utils::setUpRegistry(m_context);
    event::utils::hookAllListeners(m_context);

    preload_utils::preloadAllGameAssets(m_context);

    m_context.gameTime = 0.0f;
    m_context.currentPlayer = entt::null;
    m_context.factionManager.clear();
    m_context.hudManager.reset();
    m_context.match.initFleetRoster(m_context.config);

    m_systemUnitSpawn.deployInitialFleet(m_context);
    spawnSunAndStars(m_context);
    spawnMapAsteroids(m_context);
    SetMousePosition(GetScreenWidth() / 2, GetScreenHeight() / 2);
    
    m_context.mainCamera.position = Vector3{ 0.0f, 1.0f, 4.0f };
    m_context.mainCamera.target = Vector3{ 0.0f, 0.0f, 0.0f };
    m_context.mainCamera.up = Vector3{ 0.0f, 1.0f, 0.0f };
    m_context.mainCamera.fovy = 45.0f;
    m_context.mainCamera.projection = CAMERA_PERSPECTIVE;

    m_context.hudManager.setObservedEntity(m_context.currentPlayer);
    m_systemCameraFollowPlayer.update(m_context, 0.0f);
    m_context.hudManager.update(0.0f, m_context);

    m_context.soundManager.playImmediate(m_context.config, "sounds.gameStart", 0.25f);
}

void Game::onEnter() {
    m_context.soundManager.playMusic();
}

void Game::onExit() {
    m_context.soundManager.stopMusic();
}

PageTransition Game::update(float dt) {
    m_context.gameTime += dt;
    m_context.soundManager.updateMusic();
    handleAutopilotToggle();

    // --- Update systems ---
    m_systemPlayerMoveControl.update(m_context, dt);
    m_systemTargetPerception.update(m_context, dt);
    m_systemAiFindTarget.update(m_context, dt);
    m_systemAiMoveControl.update(m_context, dt);
    m_systemAiShootControl.update(m_context, dt);
    m_systemWarpStaging.update(m_context, dt);
    m_systemProcessMoveRequest.update(m_context, dt);
    m_systemWarp.update(m_context, dt);

    // move before weapon fire, bullets will spawn with initial movement instead
    m_systemEntityMovement.update(m_context, dt);
    m_systemSoftBoundary.update(m_context, dt);
    m_systemEntityAnchor.update(m_context, dt);

    m_systemAmmoReload.update(m_context, dt);
    m_systemBulletTargetAim.update(m_context, dt);
    m_systemWeaponParentControlAim.update(m_context, dt);
    m_systemWeaponParentControlShoot.update(m_context, dt);
    m_systemPlayerShootControl.update(m_context, dt);  // override parent control shoot
    m_systemWeaponUpdateCooldown.update(m_context, dt);
    m_systemWeaponUpdateCanFire.update(m_context, dt);
    m_systemWeaponUpdateCharged.update(m_context, dt);
    m_systemWeaponShoot.update(m_context, dt);
    m_systemSpecialWeaponShoot.update(m_context, dt);
    m_systemWeaponUpdateFireStatus.update(m_context, dt);

    m_systemEntityTransformation.update(m_context, dt);
    m_systemSyncModelRotation.update(m_context, dt);
    m_systemUpdateTrails.update(m_context, dt);
    
    m_systemDetectEntityCollision.update(m_context, dt);
    m_context.dispatcher.update();
    m_systemSoundSfx.update(m_context, dt);
    m_systemEnergyShield.update(m_context, dt);

    m_systemAsteroidRespawn.update(m_context, dt);
    m_systemEntityAnchorRelease.update(m_context, dt);
    m_systemEntityLifetime.update(m_context, dt);
    m_systemCleanOutOfBound.update(m_context, dt);
    m_systemDelayedDamage.update(m_context, dt);
    m_systemHpCleanup.update(m_context, dt);
    m_systemHpRegen.update(m_context, dt);

    m_systemUnitSpawn.update(m_context, dt);
    m_context.match.evaluateElimination(m_context.registry, m_context.gameTime);
    m_context.hudManager.setObservedEntity(m_context.currentPlayer);
    m_systemCameraFollowPlayer.update(m_context, dt);
    m_context.soundManager.update(m_context.mainCamera);
    m_systemHudWarning.update(m_context, dt);
    m_context.hudManager.update(dt, m_context);

    if (IsKeyPressed(KEY_ESCAPE)) {
        return PageTransition::change(EngineState::MENU);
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

    return PageTransition::none();
}

void Game::render(float dt) {
    m_renderer.render(dt, m_context.hudManager.getRenderingCamera());
    m_hudRenderer.renderAll(dt);
}

PageTransition Game::step(float dt) {
    const PageTransition transition = update(dt);
    BeginDrawing();
    ClearBackground(BLACK);
    render(dt);
    EndDrawing();
    return transition;
}

EngineState Game::run() {
    onEnter();
    EngineState nextState = EngineState::GAME;

    while (!WindowShouldClose() && nextState == EngineState::GAME) {
        const float dt = GetFrameTime();
        const PageTransition transition = step(dt);
        if (transition.command == NavigationCommand::CHANGE || transition.command == NavigationCommand::PUSH) {
            nextState = transition.targetState;
        } else if (transition.command == NavigationCommand::EXIT || transition.command == NavigationCommand::POP) {
            nextState = EngineState::MENU;
        }
    }

    onExit();
    return nextState;
}
