#include "catch2/catch_amalgamated.hpp"
#include "classes/renderer.hpp"
#include "game_context.hpp"
#include "raylib.h"

TEST_CASE("Renderer allocates 1/4 resolution downsampled bloom target and cleans up idempotently", "[integration][render][bloom]")
{
	if (!IsWindowReady())
	{
		SetConfigFlags(FLAG_WINDOW_HIDDEN);
		InitWindow(640, 480, "headless_test");
	}

	GameContext context;
	{
		Renderer renderer(context);
		// Before render/updateRenderTarget, target is empty
		CHECK(renderer.getBloomTarget().id == 0);

		Camera3D cam{};
		cam.position = Vector3{0.0f, 0.0f, 10.0f};
		cam.target = Vector3{0.0f, 0.0f, 0.0f};
		cam.up = Vector3{0.0f, 1.0f, 0.0f};
		cam.fovy = 60.0f;
		cam.projection = CAMERA_PERSPECTIVE;

		renderer.render(1.0f / 60.0f, cam);

		const RenderTexture2D &sceneTarget = renderer.getSceneTarget();
		const RenderTexture2D &bloomTarget = renderer.getBloomTarget();

		CHECK(sceneTarget.id > 0);
		CHECK(bloomTarget.id > 0);
		CHECK(sceneTarget.texture.width == GetScreenWidth());
		CHECK(sceneTarget.texture.height == GetScreenHeight());
		CHECK(bloomTarget.texture.width == GetScreenWidth() / 4);
		CHECK(bloomTarget.texture.height == GetScreenHeight() / 4);
	}
	// After renderer destruction, resources should be cleanly unloaded without crash
	SUCCEED("Renderer with downsampled bloom target destroyed cleanly");
}

TEST_CASE("Renderer clears bloom target and screen between frames without trail accumulation", "[integration][render][bloom]")
{
	if (!IsWindowReady())
	{
		SetConfigFlags(FLAG_WINDOW_HIDDEN);
		InitWindow(640, 480, "headless_test");
	}

	GameContext context;
	Renderer renderer(context);

	Camera3D cam{};
	cam.position = Vector3{0.0f, 0.0f, 10.0f};
	cam.target = Vector3{0.0f, 0.0f, 0.0f};
	cam.up = Vector3{0.0f, 1.0f, 0.0f};
	cam.fovy = 60.0f;
	cam.projection = CAMERA_PERSPECTIVE;

	// Render frame 1
	BeginDrawing();
	renderer.render(1.0f / 60.0f, cam);
	EndDrawing();

	const RenderTexture2D &bloomTarget = renderer.getBloomTarget();
	REQUIRE(bloomTarget.id > 0);

	// Render frame 2 with empty scene
	BeginDrawing();
	renderer.render(1.0f / 60.0f, cam);
	EndDrawing();

	// Inspect bloom target texture: with empty scene, bloom target must not retain accumulated artifacts
	Image bloomImg = LoadImageFromTexture(bloomTarget.texture);
	Color *pixels = LoadImageColors(bloomImg);
	REQUIRE(pixels != nullptr);
	// In an empty scene without glowing entities, every pixel in bloomTarget should be black (0, 0, 0)
	bool allBlack = true;
	const int pixelCount = bloomTarget.texture.width * bloomTarget.texture.height;
	for (int i = 0; i < pixelCount; ++i)
	{
		if (pixels[i].r > 5 || pixels[i].g > 5 || pixels[i].b > 5)
		{
			allBlack = false;
			break;
		}
	}
	UnloadImageColors(pixels);
	UnloadImage(bloomImg);
	CHECK(allBlack);
}

