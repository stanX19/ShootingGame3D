#include "shoot_3d.hpp"
#include "renderer.hpp"
#include "entities.hpp"
#include "rlgl.h"
#include <iostream>

int main() {
    InitWindow(1280, 720, "QA Test Black Screen");
    SetTargetFPS(60);

    GameContext context;
    context.config.init({
        {"audio", "assets/config/audio.json"},
        {"debug", "assets/config/debug.json"},
        {"game", "assets/config/game.json"},
        {"hud", "assets/config/hud.json"},
        {"loadout", "assets/config/loadout.json"},
        {"physics", "assets/config/physics.json"},
        {"settings", "assets/config/settings.json"},
        {"sounds", "assets/config/sounds.json"},
        {"units", "assets/config/units.json"},
        {"weapons", "assets/config/weapons.json"},
        {"turrets", "assets/config/turrets.json"},
        {"spaceship", "assets/config/spaceships.json"}
    });

    Renderer renderer(context);
    spawnSunAndStars(context);

    // Spawn a test shaded ship at (0, 0, 0)
    entt::entity ship = context.registry.create();
    t_model_id shipModel = context.modelManager.createCube(4.0f, 2.0f, 8.0f);
    context.registry.emplace<physics::Position>(ship, physics::Position{Vector3{0.0f, 0.0f, 0.0f}});
    context.registry.emplace<render::RenderBody>(ship, render::RenderBody{shipModel, BLUE, 1.0f});
    context.registry.emplace<render::tag::Shaded>(ship);

    // Spawn a glowing laser bolt at (5.0f, 0.0f, 0.0f)
    entt::entity laser = context.registry.create();
    t_model_id laserModel = context.modelManager.createSphere(16, 16, 0.5f);
    context.registry.emplace<physics::Position>(laser, physics::Position{Vector3{5.0f, 0.0f, 0.0f}});
    context.registry.emplace<render::RenderBody>(laser, render::RenderBody{laserModel, RED, 1.0f});
    context.registry.emplace<render::Glowing>(laser, render::Glowing{RED, 1.0f, 1.0f});

    Camera3D camera{};
    camera.position = Vector3{ 0.0f, 15.0f, 30.0f };
    camera.target = Vector3{ 0.0f, 0.0f, 0.0f };
    camera.up = Vector3{ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    for (int i = 0; i < 5; ++i) {
        BeginDrawing();
        ClearBackground(BLACK);
        renderer.render(0.016f, camera);
        EndDrawing();
    }

    // Capture scene render target image directly from FBO texture
    Image img = LoadImageFromTexture(renderer.getSceneTarget().texture);
    ImageFlipVertical(&img);
    ExportImage(img, "assets/snapshots/qa_scene_target.png");
    UnloadImage(img);

    // Capture screen directly
    Image screenImg = LoadImageFromScreen();
    ExportImage(screenImg, "assets/snapshots/qa_screen_direct.png");
    UnloadImage(screenImg);

    std::cout << "Exported qa_scene_target.png and qa_screen_direct.png successfully" << std::endl;
    CloseWindow();
    return 0;
}
