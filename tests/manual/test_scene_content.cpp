#include "shoot_3d.hpp"
#include "renderer.hpp"
#include "entities.hpp"
#include <iostream>

int main() {
    InitWindow(1280, 720, "Test Scene Content");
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
    spawnPlayer(context);

    Camera3D camera{};
    camera.position = Vector3{ 0.0f, 5.0f, 20.0f };
    camera.target = Vector3{ 0.0f, 0.0f, 0.0f };
    camera.up = Vector3{ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    // Render 1 frame
    BeginDrawing();
    renderer.render(0.016f, camera);
    EndDrawing();

    // Inspect m_sceneTarget directly
    Image img = LoadImageFromTexture(renderer.getSceneTarget().texture);
    int nonBlackPixels = 0;
    int glowingPixels = 0;
    int normalObjectPixels = 0;

    Color *pixels = LoadImageColors(img);
    for (int i = 0; i < img.width * img.height; ++i) {
        if (pixels[i].r > 0 || pixels[i].g > 0 || pixels[i].b > 0) {
            nonBlackPixels++;
            if (pixels[i].a > 0) glowingPixels++;
            else normalObjectPixels++;
        }
    }
    std::cout << "Scene target total pixels: " << img.width * img.height << std::endl;
    std::cout << "Non-black pixels: " << nonBlackPixels << std::endl;
    std::cout << "Pixels with alpha > 0 (glowing): " << glowingPixels << std::endl;
    std::cout << "Pixels with alpha == 0 (normal): " << normalObjectPixels << std::endl;

    UnloadImageColors(pixels);
    UnloadImage(img);
    CloseWindow();
    return 0;
}
