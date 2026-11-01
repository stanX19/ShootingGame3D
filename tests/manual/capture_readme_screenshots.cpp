#include "shoot_3d.hpp"
#include "engine.hpp"
#include "game.hpp"
#include "game_menu.hpp"
#include "game_hangar.hpp"
#include "settings_menu.hpp"
#include "entities.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/weapon.hpp"
#include "components/warp.hpp"
#include "components/combat.hpp"
#include "utils/vector_rotation_utils.hpp"

#include <filesystem>
#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <map>
#include <functional>
#include <algorithm>

namespace {

const std::string SCREENSHOTS_DIR = "../scratch/readme_screenshots/";

bool ensureOutputDirectory() {
	std::error_code ec;
	std::filesystem::remove_all(SCREENSHOTS_DIR, ec);
	std::filesystem::create_directories(SCREENSHOTS_DIR, ec);
	return !ec;
}

bool screenshot(const std::string &filename) {
	const std::string fullPath = SCREENSHOTS_DIR + filename;
	Image image = LoadImageFromScreen();
	const bool saved = ExportImage(image, fullPath.c_str());
	UnloadImage(image);
	if (saved) {
		std::cout << "[CAPTURE SUCCESS] " << fullPath << std::endl;
	} else {
		std::cerr << "[CAPTURE ERROR] Failed to export: " << fullPath << std::endl;
	}
	return saved;
}

bool isEntityInScreen(const Vector3 &pos, const Camera3D &camera, float margin = 40.0f) {
	const Vector3 toPos = Vector3Subtract(pos, camera.position);
	const Vector3 forward = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
	if (Vector3DotProduct(toPos, forward) <= 0.0f) {
		return false;
	}
	const Vector2 screenPos = GetWorldToScreen(pos, camera);
	const float screenW = static_cast<float>(GetScreenWidth());
	const float screenH = static_cast<float>(GetScreenHeight());
	return (screenPos.x >= margin && screenPos.x <= (screenW - margin) &&
			screenPos.y >= margin && screenPos.y <= (screenH - margin));
}

bool isEnemyInFrustum(const GameContext &context, entt::entity &outEnemy) {
	const auto *playerFac = context.registry.try_get<faction::Faction>(context.currentPlayer);
	const auto view = context.registry.view<const physics::Position, const combat::HP, const faction::Faction>();
	for (const auto entity : view) {
		if (entity == context.currentPlayer) {
			continue;
		}
		if (playerFac && view.get<const faction::Faction>(entity).value == playerFac->value) {
			continue;
		}
		const Vector3 &pos = view.get<const physics::Position>(entity).value;
		if (Vector3Distance(pos, context.mainCamera.position) > 4000.0f) {
			continue;
		}
		if (isEntityInScreen(pos, context.mainCamera)) {
			outEnemy = entity;
			return true;
		}
	}
	return false;
}

bool isFiringProjectiles(const GameContext &context, entt::entity entity) {
	if (!context.registry.valid(entity)) {
		return false;
	}
	const auto bulletView = context.registry.view<const identity::Owner, const weapon::tag::Bullet>();
	for (const auto [bulletEntity, owner] : bulletView.each()) {
		if (owner.root == entity) {
			return true;
		}
	}
	const auto missileView = context.registry.view<const identity::Owner, const weapon::tag::Missile>();
	for (const auto [missileEntity, owner] : missileView.each()) {
		if (owner.root == entity) {
			return true;
		}
	}
	return false;
}

bool isWarping(const GameContext &context, entt::entity entity) {
	return context.registry.valid(entity) && context.registry.all_of<warp::Warp>(entity);
}

bool isSpeedingUp(const GameContext &context, entt::entity entity) {
	if (!context.registry.valid(entity)) {
		return false;
	}
	const auto *vel = context.registry.try_get<physics::Velocity>(entity);
	if (vel == nullptr) {
		return false;
	}
	return Vector3Length(vel->value) > 25.0f;
}

bool isAsteroidInFrustum(const GameContext &context, entt::entity &outAsteroid) {
	const auto view = context.registry.view<const physics::Position, const identity::tag::Asteroid>();
	for (const auto entity : view) {
		const Vector3 &pos = view.get<const physics::Position>(entity).value;
		if (Vector3Distance(pos, context.mainCamera.position) > 3000.0f) {
			continue;
		}
		if (isEntityInScreen(pos, context.mainCamera)) {
			outAsteroid = entity;
			return true;
		}
	}
	return false;
}

bool isEnemyInCombatEngagement(const GameContext &context, entt::entity &outEnemy) {
	if (!context.registry.valid(context.currentPlayer)) {
		return false;
	}
	const auto *playerPos = context.registry.try_get<physics::Position>(context.currentPlayer);
	const auto *playerRot = context.registry.try_get<physics::Rotation>(context.currentPlayer);
	if (!playerPos || !playerRot) {
		return false;
	}
	const Vector3 forward = getForwardVector(playerRot->value);
	const auto *playerFac = context.registry.try_get<faction::Faction>(context.currentPlayer);

	const auto view = context.registry.view<const physics::Position, const combat::HP, const faction::Faction>();
	for (const auto entity : view) {
		if (entity == context.currentPlayer) {
			continue;
		}
		if (playerFac && view.get<const faction::Faction>(entity).value == playerFac->value) {
			continue;
		}
		const Vector3 &pos = view.get<const physics::Position>(entity).value;
		const Vector3 toEnemy = pos - playerPos->value;
		const float dist = Vector3Length(toEnemy);
		const float maxCombatDist = static_cast<float>(context.config.COMBAT_DIST) * 0.35f;
		if (dist > maxCombatDist) {
			continue;
		}
		const float dot = Vector3DotProduct(forward, Vector3Normalize(toEnemy));
		if (dot < cosf(DEG2RAD * 22.0f)) {
			continue;
		}
		const auto &hp = view.get<const combat::HP>(entity);
		if (hp.value >= hp.maxValue) {
			continue;
		}
		const bool isFighting = isFiringProjectiles(context, context.currentPlayer) || isFiringProjectiles(context, entity);
		if (!isFighting || !isEntityInScreen(pos, context.mainCamera, 120.0f)) {
			continue;
		}
		outEnemy = entity;
		return true;
	}
	return false;
}

struct ScreenshotChecklistItem {
	std::string filename;
	std::string title;
	std::string description;
	std::function<bool(const GameContext &, int)> trigger;
	int distinctCopy = 1;
	float cooldown = 20.0f;
	int capturedCount = 0;
	float currentCooldown = 0.0f;
};

std::string resolveCaptureFilename(const std::string &baseFilename, int copyIndex, int totalCopies) {
	if (totalCopies <= 1) {
		return baseFilename;
	}
	const std::string ext = ".png";
	const auto dotPos = baseFilename.rfind(ext);
	if (dotPos != std::string::npos) {
		return baseFilename.substr(0, dotPos) + "_" + std::to_string(copyIndex) + ext;
	}
	return baseFilename + "_" + std::to_string(copyIndex) + ext;
}

struct CapturedItem {
	std::string filename;
	std::string title;
	std::string description;
};

void generateGalleryMarkdown(std::vector<CapturedItem> items) {
	std::sort(items.begin(), items.end(), [](const CapturedItem &a, const CapturedItem &b) {
		return a.filename < b.filename;
	});
	const std::string galleryPath = SCREENSHOTS_DIR + "GALLERY.md";
	std::ofstream out(galleryPath);
	if (!out.is_open()) {
		return;
	}
	out << "# Gameplay & UI Screenshot Gallery\n\n";
	out << "Generated by `make test-manual TEST=capture_readme_screenshots`.\n\n";
	out << "| Preview | Screen / Moment | Description |\n";
	out << "| :--- | :--- | :--- |\n";
	for (const auto &item : items) {
		out << "| ![" << item.title << "](" << item.filename << ") | **" << item.title << "** | " << item.description << " |\n";
	}
	out << "\n## Copy-Paste for Project README.md\n\n```markdown\n";
	for (const auto &item : items) {
		out << "### " << item.title << "\n";
		out << item.description << "\n\n";
		out << "![" << item.title << "](scratch/readme_screenshots/" << item.filename << ")\n\n";
	}
	out << "```\n";
	std::cout << "[GALLERY CREATED] " << galleryPath << std::endl;
}

void attachPlayerAutopilot(GameContext &context) {
	if (!context.registry.valid(context.currentPlayer)) {
		return;
	}
	if (context.registry.all_of<weapon::tag::PlayerControlledFire>(context.currentPlayer)) {
		context.registry.remove<weapon::tag::PlayerControlledFire>(context.currentPlayer);
	}
	context.registry.emplace_or_replace<spaceship::MoveTarget>(context.currentPlayer);
	context.registry.emplace_or_replace<weapon::tag::AIControlledAim>(context.currentPlayer);
	context.registry.emplace_or_replace<weapon::tag::AIControlledFire>(context.currentPlayer);
	context.registry.emplace_or_replace<spaceship::AIMoveControl>(
		context.currentPlayer,
		spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE
	);

	const auto view = context.registry.view<const weapon::WeaponParent>();
	for (const auto [weapEntity, parent] : view.each()) {
		if (parent.parent == context.currentPlayer) {
			if (context.registry.all_of<weapon::tag::AIControlledAim>(weapEntity)) {
				context.registry.remove<weapon::tag::AIControlledAim>(weapEntity);
			}
			if (context.registry.all_of<weapon::tag::AIControlledFire>(weapEntity)) {
				context.registry.remove<weapon::tag::AIControlledFire>(weapEntity);
			}
			context.registry.emplace_or_replace<weapon::tag::FollowParentAim>(weapEntity);
			context.registry.emplace_or_replace<weapon::tag::FollowParentFire>(weapEntity);
		}
	}
}

} // namespace

int main(int argc, char **argv) {
	bool interactiveMode = false;
	bool showWindow = false;
	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--interactive" || arg == "-i") {
			interactiveMode = true;
			showWindow = true;
		} else if (arg == "--show" || arg == "-s") {
			showWindow = true;
		}
	}

	ensureOutputDirectory();

	if (!showWindow) {
		SetConfigFlags(FLAG_WINDOW_HIDDEN);
	}
	InitWindow(1600, 900, "Screenshot Capture Pipeline");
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
	context.weaponRegistry.init(context.config);

	std::vector<CapturedItem> gallery;

	if (interactiveMode) {
		std::cout << "\n=== Interactive Gameplay Screenshot Capture Mode ===" << std::endl;
		std::cout << "Controls: F12 = Take Instant Screenshot, P = Toggle AI Autopilot, ESC = Exit" << std::endl;
		Game game(context);
		game.reset();
		int manualCaptureIndex = 1;
		bool autopilotActive = false;
		EngineState nextState = EngineState::GAME;

		while (!WindowShouldClose() && nextState == EngineState::GAME) {
			const float dt = GetFrameTime();
			if (IsKeyPressed(KEY_P)) {
				autopilotActive = !autopilotActive;
				if (autopilotActive) {
					attachPlayerAutopilot(context);
					std::cout << "[AUTOPILOT] Enabled" << std::endl;
				} else if (context.registry.valid(context.currentPlayer)) {
					context.registry.remove<spaceship::AIMoveControl>(context.currentPlayer);
					context.registry.remove<weapon::tag::AIControlledAim>(context.currentPlayer);
					context.registry.remove<weapon::tag::AIControlledFire>(context.currentPlayer);
					std::cout << "[AUTOPILOT] Disabled" << std::endl;
				}
			}

			game.step(dt);

			if (autopilotActive) {
				DrawText("[AUTOPILOT ENGAGED]", 20, 95, 20, GREEN);
			}

			entt::entity enemy = entt::null;
			entt::entity asteroid = entt::null;
			const bool enemyVis = isEnemyInFrustum(context, enemy);
			const bool astVis = isAsteroidInFrustum(context, asteroid);
			const bool playerFiring = isFiringProjectiles(context, context.currentPlayer);
			const bool enemyFiring = enemyVis && isFiringProjectiles(context, enemy);
			const bool warping = isWarping(context, context.currentPlayer);
			const bool speeding = isSpeedingUp(context, context.currentPlayer);

			if (playerFiring && enemyVis && enemyFiring) {
				DrawText("[TRIGGER] Combat Dogfight Active!", 20, 20, 20, RED);
			}
			if (warping) {
				DrawText("[TRIGGER] Warp Jump Active!", 20, 45, 20, SKYBLUE);
			}
			if (speeding && astVis && enemyVis) {
				DrawText("[TRIGGER] High-Speed Asteroid Chase Active!", 20, 70, 20, ORANGE);
			}

			if (IsKeyPressed(KEY_F12)) {
				const std::string filename = "manual_capture_" + std::to_string(manualCaptureIndex++) + ".png";
				screenshot(filename);
			}
			if (IsKeyPressed(KEY_ESCAPE)) {
				break;
			}
		}
		context.soundManager.shutdown();
		context.modelManager.unloadAll();
		CloseWindow();
		return 0;
	}

	std::cout << "\n=== Running Automated README Screenshot Pipeline ===" << std::endl;

	// -------------------------------------------------------------
	// 1. Menu Screen
	// -------------------------------------------------------------
	{
		std::cout << "[Step 1/4] Capturing Main Menu..." << std::endl;
		GameMenu menu(context);
		EngineState state = EngineState::MENU;
		for (int frame = 0; frame < 15; ++frame) {
			menu.renderFrame(0.016f, state);
		}
		const std::string file = "01_main_menu.png";
		screenshot(file);
		gallery.push_back({file, "Main Menu Screen", "Interactive start screen featuring animated orbital sun, starfield backdrop, and stylized neon UI buttons."});
	}

	// -------------------------------------------------------------
	// 2. Settings Screen
	// -------------------------------------------------------------
	{
		std::cout << "[Step 2/4] Capturing Settings Menu..." << std::endl;
		SettingsMenu settings(context);
		EngineState state = EngineState::SETTINGS;
		for (int frame = 0; frame < 8; ++frame) {
			settings.renderFrame(0.016f, state);
		}
		const std::string file = "02_settings_menu.png";
		screenshot(file);
		gallery.push_back({file, "Settings Configuration", "Settings screen with volume, screen shake, bloom intensity, sensitivity, and HUD toggle options."});
	}

	// -------------------------------------------------------------
	// 3. 100% Authentic Gameplay Session (Checklist-Driven)
	// -------------------------------------------------------------
	{
		std::cout << "[Step 3/4] Starting 100% Authentic Gameplay Session..." << std::endl;
		Game game(context);
		game.reset();
		attachPlayerAutopilot(context);

		int postWarpFrames = 0;
		const double sessionStartTime = GetTime();
		const float MAX_SESSION_SECONDS = 300.0f; // 5-minute safety ceiling
		float totalSimTime = 0.0f;

		std::vector<ScreenshotChecklistItem> checklist = {
			{
				"04_moment_warp_jump.png",
				"Hyper-Speed Warp Jump",
				"Real gameplay capture of player ship in hyper-speed warp trajectory.",
				[](const GameContext &ctx, int) {
					if (!ctx.registry.valid(ctx.currentPlayer)) {
						return false;
					}
					if (!ctx.registry.all_of<warp::Warp>(ctx.currentPlayer)) {
						return false;
					}
					const auto *vel = ctx.registry.try_get<physics::Velocity>(ctx.currentPlayer);
					if (!vel) {
						return false;
					}
					const float accelRate = ctx.config.warp.speed / 1.0f;
					const float maxBrakingSpeed = std::sqrt(2.0f * accelRate * 2000.0f);
					const float effectiveWarpSpeed = std::min(ctx.config.warp.speed, maxBrakingSpeed);
					return Vector3Length(vel->value) >= effectiveWarpSpeed * 0.8f;
				}
			},
			{
				"05_gameplay_flight_hud.png",
				"In-Game Cockpit HUD",
				"Full-featured HUD showcasing radar scanner, target reticle, energy shield telemetry, and dynamic horizon orientation.",
				[&postWarpFrames](const GameContext &ctx, int) {
					if (!ctx.registry.valid(ctx.currentPlayer)) {
						return false;
					}
					if (ctx.registry.all_of<warp::Warp>(ctx.currentPlayer) ||
					    ctx.registry.all_of<warp::WarpStaging>(ctx.currentPlayer)) {
						return false;
					}
					postWarpFrames++;
					const auto *vel = ctx.registry.try_get<physics::Velocity>(ctx.currentPlayer);
					const float speed = vel ? Vector3Length(vel->value) : 0.0f;
					const std::string shipId = ctx.config.getString("loadout.shipId", "interceptor_quad");
					const float maxSpd = ctx.config.units().get(shipId).stats.maxSpeed;
					return postWarpFrames >= 30 && speed >= maxSpd * 0.2f && speed <= maxSpd * 1.05f;
				}
			},
			{
				"06_moment_boost_asteroid_enemy.png",
				"High-Speed Asteroid Field Pursuit",
				"Player engaging engine boost while navigating dense asteroid obstacles with hostile combatants in visual contact.",
				[](const GameContext &ctx, int frame) {
					if (frame < 250) {
						return false;
					}
					if (!ctx.registry.valid(ctx.currentPlayer)) {
						return false;
					}
					const auto *vel = ctx.registry.try_get<physics::Velocity>(ctx.currentPlayer);
					const std::string shipId = ctx.config.getString("loadout.shipId", "interceptor_quad");
					const float maxSpd = ctx.config.units().get(shipId).stats.maxSpeed;
					if (!vel || Vector3Length(vel->value) < maxSpd * 0.8f) {
						return false;
					}
					entt::entity asteroid = entt::null;
					entt::entity enemy = entt::null;
					return isAsteroidInFrustum(ctx, asteroid) && (isEnemyInFrustum(ctx, enemy) || frame > 450);
				}
			},
			{
				"07_moment_combat_dogfight.png",
				"Active Tactical Dogfight",
				"Dual combat exchange featuring reciprocal laser salvos, muzzle glow effects, and locked target reticles.",
				[](const GameContext &ctx, int) {
					entt::entity target = entt::null;
					return isEnemyInCombatEngagement(ctx, target);
				},
				3,      // distinctCopy = 3
				20.0f   // cooldown = 20.0f seconds
			}
		};

		const float dt = 0.016f;
		for (int frame = 0; !checklist.empty(); ++frame) {
			if (GetTime() - sessionStartTime >= MAX_SESSION_SECONDS || totalSimTime >= MAX_SESSION_SECONDS) {
				std::cout << "[TIMEOUT] 5-minute safety ceiling reached, exiting gameplay capture." << std::endl;
				break;
			}
			game.step(dt);
			totalSimTime += dt;

			if (!context.registry.valid(context.currentPlayer)) {
				continue;
			}
			if (!context.registry.all_of<spaceship::AIMoveControl>(context.currentPlayer)) {
				attachPlayerAutopilot(context);
			}

			for (auto it = checklist.begin(); it != checklist.end(); ) {
				if (it->currentCooldown > 0.0f) {
					it->currentCooldown -= dt;
					++it;
					continue;
				}
				if (it->trigger(context, frame)) {
					const int copyIndex = it->capturedCount + 1;
					const std::string actualFile = resolveCaptureFilename(it->filename, copyIndex, it->distinctCopy);
					screenshot(actualFile);
					const std::string title = (it->distinctCopy > 1)
						? (it->title + " (Variant " + std::to_string(copyIndex) + ")")
						: it->title;
					gallery.push_back({actualFile, title, it->description});
					it->capturedCount++;
					if (it->capturedCount < it->distinctCopy) {
						it->currentCooldown = it->cooldown;
						++it;
					} else {
						it = checklist.erase(it);
					}
				} else {
					++it;
				}
			}
		}
	}

	// -------------------------------------------------------------
	// 4. Hangar Screen Variants (Ships & Weapons)
	// -------------------------------------------------------------
	{
		std::cout << "[Step 4/4] Capturing Hangar Variants..." << std::endl;
		GameHangar hangar(context);
		EngineState state = EngineState::HANGAR;
		hangar.setup();

		const std::vector<std::string> &shipIds = hangar.getAvailableShipIds();
		const std::vector<std::string> &stdWeapons = hangar.getAvailableStandardWeapons();
		const std::vector<std::string> &specWeapons = hangar.getAvailableSpecialWeapons();

		// Auto-select and capture every ship registered in the game
		std::string maxMountShipId = shipIds.empty() ? "" : shipIds.front();
		std::size_t maxMounts = 0;

		for (const auto &shipId : shipIds) {
			hangar.selectShipById(shipId);
			const auto &unitDef = context.config.units().get(shipId);
			const std::size_t mounts = hangar.selectedMountCount();
			if (mounts > maxMounts) {
				maxMounts = mounts;
				maxMountShipId = shipId;
			}

			for (int frame = 0; frame < 15; ++frame) {
				hangar.renderFrame(0.016f, state);
			}
			const std::string file = "03_hangar_ship_" + shipId + ".png";
			screenshot(file);
			gallery.push_back({
				file,
				"Hangar: " + unitDef.name,
				"Ship loadout preview for " + unitDef.name + " showing 3D hull, stats (HP: " +
				std::to_string(static_cast<int>(unitDef.stats.hp)) + ", Shield: " +
				std::to_string(static_cast<int>(unitDef.stats.shield)) + ", Speed: " +
				std::to_string(static_cast<int>(unitDef.stats.maxSpeed)) + "), and " +
				std::to_string(mounts) + " weapon mount slots."
			});
		}

		// Auto-select the ship with the highest mount capacity and auto-distribute weapons
		if (!maxMountShipId.empty()) {
			hangar.selectShipById(maxMountShipId);
			for (std::size_t i = 0; i < maxMounts && !stdWeapons.empty(); ++i) {
				hangar.selectTurretWeapon(i, stdWeapons[i % stdWeapons.size()]);
			}
			if (!specWeapons.empty()) {
				hangar.selectSpecialWeapon((specWeapons.size() > 1) ? specWeapons[1] : specWeapons.front());
			}
			for (int frame = 0; frame < 15; ++frame) {
				hangar.renderFrame(0.016f, state);
			}
			const std::string weaponFile = "03_hangar_custom_loadout_arsenal.png";
			screenshot(weaponFile);
			gallery.push_back({
				weaponFile,
				"Hangar: Customized Weapon Arsenal",
				"Multi-mount combat configuration showcasing distinct standard and special weaponry across all mount points."
			});
		}

		hangar.teardown();
	}

	generateGalleryMarkdown(gallery);

	std::cout << "\n[DONE] All README screenshots generated in: " << SCREENSHOTS_DIR << std::endl;
	context.soundManager.shutdown();
	context.modelManager.unloadAll();
	CloseWindow();
	return 0;
}
