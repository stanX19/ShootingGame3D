#include "shoot_3d.hpp"
#include "renderer.hpp"
#include "battlefield_hud_renderer.hpp"
#include "collision_algorithm.hpp"
#include "debug/collision_debug.hpp"
#include "entities/spaceship_factory.hpp"
#include <chrono>
#include <vector>
#include <string>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <algorithm>
#include <cstdint>
#include <filesystem>

namespace {
	enum SystemId : size_t {
		SYS_PLAYER_RESPAWN = 0,
		SYS_AI_FIND_TARGET,
		SYS_AI_MOVE_CONTROL,
		SYS_AI_SHOOT_CONTROL,
		SYS_PROCESS_MOVE_REQUEST,

		SYS_AMMO_RELOAD,
		SYS_BULLET_TARGET_AIM,
		SYS_WEAPON_PARENT_CONTROL_AIM,
		SYS_WEAPON_PARENT_CONTROL_SHOOT,
		SYS_PLAYER_SHOOT_CONTROL,
		SYS_WEAPON_UPDATE_COOLDOWN,
		SYS_WEAPON_UPDATE_CAN_FIRE,
		SYS_WEAPON_UPDATE_CHARGED,
		SYS_WEAPON_SHOOT,
		SYS_WEAPON_UPDATE_FIRE_STATUS,

		SYS_ENTITY_MOVEMENT,
		SYS_ENTITY_ANCHOR,
		SYS_ENTITY_TRANSFORMATION,

		SYS_DETECT_COLLISION,
		SYS_DISPATCHER_UPDATE,
		SYS_SOUND_UPDATE,
		SYS_SOUND_SFX,

		SYS_ENERGY_SHIELD,
		SYS_SYNC_MODEL_ROTATION,
		SYS_CAMERA_FOLLOW_PLAYER,
		SYS_HUD_WARNING,
		SYS_HUD_MANAGER_UPDATE,

		SYS_RENDERER_RENDER,
		SYS_HUD_RENDERER_RENDER,

		SYS_UNIT_SPAWN,
		SYS_ASTEROID_RESPAWN,
		SYS_ENTITY_ANCHOR_RELEASE,
		SYS_ENTITY_LIFETIME,
		SYS_CLEAN_OUT_OF_BOUND,
		SYS_DELAYED_DAMAGE,
		SYS_HP_CLEANUP,
		SYS_HP_REGEN,
		SYS_UPDATE_TRAILS,

		SYS_COUNT
	};

	struct alignas(64) SystemMetric {
		const char *name = "";
		uint64_t totalNanos = 0;
		uint64_t minNanos = UINT64_MAX;
		uint64_t maxNanos = 0;
		uint32_t sampleCount = 0;
	};

	struct BenchmarkSample {
		size_t frameIndex = 0;
		double frameTimeMs = 0.0;
		size_t totalEntities = 0;
		size_t bulletCount = 0;
		size_t collisionBodyCount = 0;
		size_t renderBodyCount = 0;
		size_t lifespanCount = 0;
		size_t trailCount = 0;
	};

	enum class BenchmarkState {
		WARMUP,
		BENCHMARKING,
		REPORT
	};

	template <SystemId ID, typename Func>
	inline void runProfiled(SystemMetric (&metrics)[SYS_COUNT], bool profiling, Func &&func) {
		if (!profiling) {
			func();
			return;
		}

		const auto start = std::chrono::high_resolution_clock::now();
		func();
		const auto end = std::chrono::high_resolution_clock::now();
		const uint64_t duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();

		SystemMetric &m = metrics[ID];
		m.totalNanos += duration;
		if (duration < m.minNanos) m.minNanos = duration;
		if (duration > m.maxNanos) m.maxNanos = duration;
		m.sampleCount++;
	}

	void initMetricNames(SystemMetric (&metrics)[SYS_COUNT]) {
		metrics[SYS_PLAYER_RESPAWN].name = "playerRespawn";
		metrics[SYS_AI_FIND_TARGET].name = "aiFindTarget";
		metrics[SYS_AI_MOVE_CONTROL].name = "aiMoveControl";
		metrics[SYS_AI_SHOOT_CONTROL].name = "aiShootControl";
		metrics[SYS_PROCESS_MOVE_REQUEST].name = "processMoveRequest";

		metrics[SYS_AMMO_RELOAD].name = "ammoReload";
		metrics[SYS_BULLET_TARGET_AIM].name = "bulletTargetAim";
		metrics[SYS_WEAPON_PARENT_CONTROL_AIM].name = "weaponParentControlAim";
		metrics[SYS_WEAPON_PARENT_CONTROL_SHOOT].name = "weaponParentControlShoot";
		metrics[SYS_PLAYER_SHOOT_CONTROL].name = "playerShootControl";
		metrics[SYS_WEAPON_UPDATE_COOLDOWN].name = "weaponUpdateCooldown";
		metrics[SYS_WEAPON_UPDATE_CAN_FIRE].name = "weaponUpdateCanFire";
		metrics[SYS_WEAPON_UPDATE_CHARGED].name = "weaponUpdateCharged";
		metrics[SYS_WEAPON_SHOOT].name = "weaponShoot";
		metrics[SYS_WEAPON_UPDATE_FIRE_STATUS].name = "weaponUpdateFireStatus";

		metrics[SYS_ENTITY_MOVEMENT].name = "entityMovement";
		metrics[SYS_ENTITY_ANCHOR].name = "entityAnchor";
		metrics[SYS_ENTITY_TRANSFORMATION].name = "entityTransformation";

		metrics[SYS_DETECT_COLLISION].name = "detectEntityCollision";
		metrics[SYS_DISPATCHER_UPDATE].name = "dispatcher.update";
		metrics[SYS_SOUND_UPDATE].name = "soundManager.update";
		metrics[SYS_SOUND_SFX].name = "soundSfx";

		metrics[SYS_ENERGY_SHIELD].name = "energyShield";
		metrics[SYS_SYNC_MODEL_ROTATION].name = "syncModelRotation";
		metrics[SYS_CAMERA_FOLLOW_PLAYER].name = "cameraFollowPlayer";
		metrics[SYS_HUD_WARNING].name = "hudWarning";
		metrics[SYS_HUD_MANAGER_UPDATE].name = "hudManager.update";

		metrics[SYS_RENDERER_RENDER].name = "renderer.Render";
		metrics[SYS_HUD_RENDERER_RENDER].name = "hudRenderer.RenderAll";

		metrics[SYS_UNIT_SPAWN].name = "unitSpawn";
		metrics[SYS_ASTEROID_RESPAWN].name = "asteroidRespawn";
		metrics[SYS_ENTITY_ANCHOR_RELEASE].name = "entityAnchorRelease";
		metrics[SYS_ENTITY_LIFETIME].name = "entityLifetime";
		metrics[SYS_CLEAN_OUT_OF_BOUND].name = "cleanOutOfBound";
		metrics[SYS_DELAYED_DAMAGE].name = "delayedDamage";
		metrics[SYS_HP_CLEANUP].name = "hpCleanup";
		metrics[SYS_HP_REGEN].name = "hpRegen";
		metrics[SYS_UPDATE_TRAILS].name = "updateTrails";
	}

	void resetMetrics(SystemMetric (&metrics)[SYS_COUNT]) {
		for (size_t i = 0; i < SYS_COUNT; i++) {
			metrics[i].totalNanos = 0;
			metrics[i].minNanos = UINT64_MAX;
			metrics[i].maxNanos = 0;
			metrics[i].sampleCount = 0;
		}
	}

	void attachPlayerAutopilot(GameContext &context) {
		if (!context.registry.valid(context.currentPlayer)) {
			return;
		}
		context.registry.emplace_or_replace<spaceship::MoveTarget>(context.currentPlayer);
		context.registry.emplace_or_replace<weapon::tag::AIControlledAim>(context.currentPlayer);
		context.registry.emplace_or_replace<weapon::tag::AIControlledFire>(context.currentPlayer);
		context.registry.emplace_or_replace<spaceship::tag::AIMoveControl>(context.currentPlayer);
	}
}

int main() {
	const std::filesystem::path projectRoot = std::filesystem::current_path();
	const int screenWidth = 1600;
	const int screenHeight = 900;

	InitWindow(screenWidth, screenHeight, "Gameplay Performance Benchmark");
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
	context.soundManager.init(context.config);
	weapon::utils::setUpRegistry(context);
	event::utils::hookAllListeners(context);

	// Preload ship models, collision proxies, and alert sounds
	for (const auto &unitId : context.config.units().ids()) {
		const auto &def = context.config.units().get(unitId);
		spaceship::factory::getModelAndMounts(context.config, context.modelManager, context.collisionBodyManager, def.spaceshipReference, 1.0f);
	}
	context.soundManager.loadSound(context.config, "sounds.collisionAlert", sound::NONE);
	context.soundManager.loadSound(context.config, "sounds.missileAlert", sound::NONE);
	context.soundManager.loadSound(context.config, "sounds.warning", sound::NONE);

	// Preload asteroid model and collision mesh
	const std::string asteroidPath = context.config.getString("units.asteroid.modelPath", "assets/Models/asteroid/asteroid_big.obj");
	const t_model_id asteroidModel = context.modelManager.loadModel(asteroidPath);
	context.collisionBodyManager.loadCollisionModel(context, asteroidModel);

	// Preload all turret models
	const std::string defaultTurret = context.config.getString("turrets.default", "assets/Models/turrets/basic_shooter/turret_basic_shooter.obj");
	context.modelManager.loadModel(defaultTurret);
	const auto turretSection = context.config.getSection("turrets.turrets");
	if (turretSection.is_object()) {
		for (const auto &[id, turretDef] : turretSection.items()) {
			if (turretDef.contains("modelPath") && turretDef["modelPath"].is_string()) {
				context.modelManager.loadModel(turretDef["modelPath"].get<std::string>());
			}
		}
	}

	// Preload shield model
	context.modelManager.loadModel("assets/Models/shield/spherical_hex_force_field.glb", 0.01f);

	// Preload explosion model
	context.modelManager.createExplosion();

	spawnPlayer(context);
	spawnSunAndStars(context);

	context.mainCamera.position = Vector3{ 0.0f, 1.0f, 4.0f };
	context.mainCamera.target = Vector3{ 0.0f, 0.0f, 0.0f };
	context.mainCamera.up = Vector3{ 0.0f, 1.0f, 0.0f };
	context.mainCamera.fovy = 45.0f;
	context.mainCamera.projection = CAMERA_PERSPECTIVE;

	// Attach autopilot to player ship
	attachPlayerAutopilot(context);

	Renderer renderer(context.mainCamera, context);
	BattlefieldHUDRenderer hudRenderer(context.mainCamera, context);

	systems::PlayerRespawn sysPlayerRespawn;
	systems::AiFindTarget sysAiFindTarget;
	systems::AiMoveControl sysAiMoveControl;
	systems::AiShootControl sysAiShootControl;
	systems::ProcessMoveRequest sysProcessMoveRequest;
	systems::AmmoReload sysAmmoReload;
	systems::BulletTargetAim sysBulletTargetAim;
	systems::WeaponParentControlAim sysWeaponParentControlAim;
	systems::WeaponParentControlShoot sysWeaponParentControlShoot;
	systems::PlayerShootControl sysPlayerShootControl;
	systems::WeaponUpdateCooldown sysWeaponUpdateCooldown;
	systems::WeaponUpdateCanFire sysWeaponUpdateCanFire;
	systems::WeaponUpdateCharged sysWeaponUpdateCharged;
	systems::WeaponShoot sysWeaponShoot;
	systems::WeaponUpdateFireStatus sysWeaponUpdateFireStatus;
	systems::EntityMovement sysEntityMovement;
	systems::EntityAnchor sysEntityAnchor;
	systems::EntityTransformation sysEntityTransformation;
	systems::DetectEntityCollision sysDetectEntityCollision;
	systems::SoundSfx sysSoundSfx;
	systems::EnergyShield sysEnergyShield;
	systems::SyncModelRotation sysSyncModelRotation;
	systems::CameraFollowPlayer sysCameraFollowPlayer;
	systems::HudWarning sysHudWarning;
	systems::UnitSpawn sysUnitSpawn;
	systems::AsteroidRespawn sysAsteroidRespawn;
	systems::EntityAnchorRelease sysEntityAnchorRelease;
	systems::EntityLifetime sysEntityLifetime;
	systems::CleanOutOfBound sysCleanOutOfBound;
	systems::DelayedDamage sysDelayedDamage;
	systems::HpCleanup sysHpCleanup;
	systems::HpRegen sysHpRegen;
	systems::UpdateTrails sysUpdateTrails;

	SystemMetric metrics[SYS_COUNT];
	initMetricNames(metrics);

	std::vector<BenchmarkSample> samples;
	samples.reserve(10000);

	BenchmarkState state = BenchmarkState::WARMUP;
	double benchmarkTimer = 0.0;
	const double BENCHMARK_DURATION = getenv("BENCHMARK_DURATION_SECONDS") ? std::atof(getenv("BENCHMARK_DURATION_SECONDS")) : 10.0;
	float smoothedFps = 60.0f;
	size_t currentFrame = 0;
	const double gameLoopStartTime = GetTime();

	while (!WindowShouldClose()) {
		float rawDt = GetFrameTime();
		float dt = (currentFrame == 0 || rawDt > 0.1f) ? (1.0f / 60.0f) : rawDt;
		currentFrame++;
		float instantaneousFps = dt > 0.0001f ? (1.0f / dt) : 60.0f;
		smoothedFps = smoothedFps * 0.92f + instantaneousFps * 0.08f;

		const double elapsedSinceStart = GetTime() - gameLoopStartTime;

		// State transitions
		if (state == BenchmarkState::WARMUP) {
			const double warmupLimit = getenv("BENCHMARK_WARMUP_SECONDS") ? std::atof(getenv("BENCHMARK_WARMUP_SECONDS")) : 15.0;
			if ((smoothedFps < 30.0f && currentFrame > 180) || elapsedSinceStart >= warmupLimit || IsKeyPressed(KEY_B) || IsKeyPressed(KEY_SPACE)) {
				state = BenchmarkState::BENCHMARKING;
				benchmarkTimer = 0.0;
				resetMetrics(metrics);
				samples.clear();
				g_collisionDiagnosticStats.reset();
				std::cout << "\n=================================================================================" << std::endl;
				std::cout << ">>> BENCHMARK TRIGGERED (FPS: " << smoothedFps << ", Time: " << elapsedSinceStart << "s)! Profiling for " << BENCHMARK_DURATION << " seconds... <<<" << std::endl;
				std::cout << "=================================================================================\n" << std::endl;
			}
		} else if (state == BenchmarkState::BENCHMARKING) {
			benchmarkTimer += dt;
			if (benchmarkTimer >= BENCHMARK_DURATION) {
				state = BenchmarkState::REPORT;
			}
		}

		const bool isProfiling = (state == BenchmarkState::BENCHMARKING);

		// --- Frame Simulation Probes (O(1) inlined enum index, zero allocation) ---
		runProfiled<SYS_PLAYER_RESPAWN>(metrics, isProfiling, [&]() { sysPlayerRespawn.update(context, dt); });
		if (context.registry.valid(context.currentPlayer) && !context.registry.all_of<spaceship::tag::AIMoveControl>(context.currentPlayer)) {
			attachPlayerAutopilot(context);
		}
		runProfiled<SYS_AI_FIND_TARGET>(metrics, isProfiling, [&]() { sysAiFindTarget.update(context, dt); });
		runProfiled<SYS_AI_MOVE_CONTROL>(metrics, isProfiling, [&]() { sysAiMoveControl.update(context, dt); });
		runProfiled<SYS_AI_SHOOT_CONTROL>(metrics, isProfiling, [&]() { sysAiShootControl.update(context, dt); });
		runProfiled<SYS_PROCESS_MOVE_REQUEST>(metrics, isProfiling, [&]() { sysProcessMoveRequest.update(context, dt); });

		runProfiled<SYS_AMMO_RELOAD>(metrics, isProfiling, [&]() { sysAmmoReload.update(context, dt); });
		runProfiled<SYS_BULLET_TARGET_AIM>(metrics, isProfiling, [&]() { sysBulletTargetAim.update(context, dt); });
		runProfiled<SYS_WEAPON_PARENT_CONTROL_AIM>(metrics, isProfiling, [&]() { sysWeaponParentControlAim.update(context, dt); });
		runProfiled<SYS_WEAPON_PARENT_CONTROL_SHOOT>(metrics, isProfiling, [&]() { sysWeaponParentControlShoot.update(context, dt); });
		runProfiled<SYS_PLAYER_SHOOT_CONTROL>(metrics, isProfiling, [&]() { sysPlayerShootControl.update(context, dt); });
		runProfiled<SYS_WEAPON_UPDATE_COOLDOWN>(metrics, isProfiling, [&]() { sysWeaponUpdateCooldown.update(context, dt); });
		runProfiled<SYS_WEAPON_UPDATE_CAN_FIRE>(metrics, isProfiling, [&]() { sysWeaponUpdateCanFire.update(context, dt); });
		runProfiled<SYS_WEAPON_UPDATE_CHARGED>(metrics, isProfiling, [&]() { sysWeaponUpdateCharged.update(context, dt); });
		runProfiled<SYS_WEAPON_SHOOT>(metrics, isProfiling, [&]() { sysWeaponShoot.update(context, dt); });
		runProfiled<SYS_WEAPON_UPDATE_FIRE_STATUS>(metrics, isProfiling, [&]() { sysWeaponUpdateFireStatus.update(context, dt); });

		runProfiled<SYS_ENTITY_MOVEMENT>(metrics, isProfiling, [&]() { sysEntityMovement.update(context, dt); });
		runProfiled<SYS_ENTITY_ANCHOR>(metrics, isProfiling, [&]() { sysEntityAnchor.update(context, dt); });
		runProfiled<SYS_ENTITY_TRANSFORMATION>(metrics, isProfiling, [&]() { sysEntityTransformation.update(context, dt); });

		runProfiled<SYS_DETECT_COLLISION>(metrics, isProfiling, [&]() { sysDetectEntityCollision.update(context, dt); });
		runProfiled<SYS_DISPATCHER_UPDATE>(metrics, isProfiling, [&]() { context.dispatcher.update(); });
		runProfiled<SYS_SOUND_UPDATE>(metrics, isProfiling, [&]() { context.soundManager.update(context.mainCamera); });
		runProfiled<SYS_SOUND_SFX>(metrics, isProfiling, [&]() { sysSoundSfx.update(context, dt); });

		runProfiled<SYS_ENERGY_SHIELD>(metrics, isProfiling, [&]() { sysEnergyShield.update(context, dt); });
		runProfiled<SYS_SYNC_MODEL_ROTATION>(metrics, isProfiling, [&]() { sysSyncModelRotation.update(context, dt); });
		runProfiled<SYS_UPDATE_TRAILS>(metrics, isProfiling, [&]() { sysUpdateTrails.update(context, dt); });
		runProfiled<SYS_CAMERA_FOLLOW_PLAYER>(metrics, isProfiling, [&]() { sysCameraFollowPlayer.update(context, dt); });
		runProfiled<SYS_HUD_WARNING>(metrics, isProfiling, [&]() { sysHudWarning.update(context, dt); });
		runProfiled<SYS_HUD_MANAGER_UPDATE>(metrics, isProfiling, [&]() {
			context.hudManager.setObservedEntity(context.currentPlayer);
			context.hudManager.update(dt, context);
		});

		BeginDrawing();
		runProfiled<SYS_RENDERER_RENDER>(metrics, isProfiling, [&]() {
			renderer.render(dt, context.hudManager.getRenderingCamera());
		});
		runProfiled<SYS_HUD_RENDERER_RENDER>(metrics, isProfiling, [&]() {
			hudRenderer.renderAll(dt);
		});

		// Realtime UI Overlay
		if (state == BenchmarkState::WARMUP) {
			DrawRectangle(10, 10, 380, 95, ColorAlpha(BLACK, 0.75f));
			DrawText("WARMUP: Fleets Battling...", 20, 20, 18, YELLOW);
			DrawText(TextFormat("FPS: %.1f (Drop < 30 triggers 10s benchmark)", smoothedFps), 20, 45, 16, smoothedFps < 30 ? RED : GREEN);
			DrawText("Press 'B' or SPACE to force trigger benchmark", 20, 72, 13, GRAY);
		} else if (state == BenchmarkState::BENCHMARKING) {
			size_t entCount = context.registry.storage<entt::entity>().size();
			size_t bulCount = context.registry.storage<tag::Bullet>().size();
			size_t colCount = context.registry.storage<CollisionBody>().size();
			size_t renCount = context.registry.storage<RenderBody>().size();

			DrawRectangle(10, 10, 380, 110, ColorAlpha(BLACK, 0.85f));
			DrawText(TextFormat("BENCHMARKING: %.1fs / %.0fs", benchmarkTimer, BENCHMARK_DURATION), 20, 20, 18, RED);
			DrawText(TextFormat("FPS: %.1f | Frame: %.2f ms", smoothedFps, dt * 1000.0f), 20, 45, 16, WHITE);
			DrawText(TextFormat("Entities: %zu | Bullets: %zu", entCount, bulCount), 20, 68, 14, SKYBLUE);
			DrawText(TextFormat("CollisionBodies: %zu | RenderBodies: %zu", colCount, renCount), 20, 88, 13, LIGHTGRAY);
		} else {
			DrawRectangle(10, 10, 480, 85, ColorAlpha(BLACK, 0.85f));
			DrawText("BENCHMARK COMPLETE!", 20, 20, 20, GREEN);
			DrawText("Diagnostic report printed to console!", 20, 45, 16, WHITE);
			DrawText("Exiting benchmark cleanly...", 20, 68, 13, GRAY);
		}

		const char *qaFramesEnv = getenv("QA_SCREENSHOT_FRAMES");
		const size_t targetQaFrames = qaFramesEnv ? static_cast<size_t>(std::max(0, std::atoi(qaFramesEnv))) : 0;
		if (targetQaFrames > 0 && currentFrame >= targetQaFrames) {
			std::filesystem::create_directories(projectRoot / "assets/snapshots");
			const std::string snapshotPath = (projectRoot / "assets/snapshots/gameplay_qa.png").string();
			Image screenshot = LoadImageFromScreen();
			ExportImage(screenshot, snapshotPath.c_str());
			UnloadImage(screenshot);
			EndDrawing();
			break;
		}

		EndDrawing();

		// System updates after drawing (matching game.cpp!)
		runProfiled<SYS_UNIT_SPAWN>(metrics, isProfiling, [&]() { sysUnitSpawn.update(context, dt); });
		runProfiled<SYS_ASTEROID_RESPAWN>(metrics, isProfiling, [&]() { sysAsteroidRespawn.update(context, dt); });
		runProfiled<SYS_ENTITY_ANCHOR_RELEASE>(metrics, isProfiling, [&]() { sysEntityAnchorRelease.update(context, dt); });
		runProfiled<SYS_ENTITY_LIFETIME>(metrics, isProfiling, [&]() { sysEntityLifetime.update(context, dt); });
		runProfiled<SYS_CLEAN_OUT_OF_BOUND>(metrics, isProfiling, [&]() { sysCleanOutOfBound.update(context, dt); });
		runProfiled<SYS_DELAYED_DAMAGE>(metrics, isProfiling, [&]() { sysDelayedDamage.update(context, dt); });
		runProfiled<SYS_HP_CLEANUP>(metrics, isProfiling, [&]() { sysHpCleanup.update(context, dt); });
		runProfiled<SYS_HP_REGEN>(metrics, isProfiling, [&]() { sysHpRegen.update(context, dt); });

		// Entity metric capture during profiling
		if (isProfiling) {
			BenchmarkSample s;
			s.frameIndex = currentFrame;
			s.frameTimeMs = static_cast<double>(dt) * 1000.0;
			s.totalEntities = context.registry.storage<entt::entity>().size();
			s.bulletCount = context.registry.storage<tag::Bullet>().size();
			s.collisionBodyCount = context.registry.storage<CollisionBody>().size();
			s.renderBodyCount = context.registry.storage<RenderBody>().size();
			s.lifespanCount = context.registry.storage<Lifespan>().size();
			s.trailCount = context.registry.storage<effect::HasSimpleTrail>().size() + context.registry.storage<effect::HasMultiTrail>().size();
			samples.push_back(s);
		}

		// Post-benchmark diagnostic report (executed once)
		if (state == BenchmarkState::REPORT) {
			if (!samples.empty()) {
				std::cout << "\n=================================================================================" << std::endl;
				std::cout << "                           GAMEPLAY BENCHMARK REPORT                             " << std::endl;
				std::cout << "=================================================================================" << std::endl;
				std::cout << "Total Frames Sampled: " << samples.size() << std::endl;
				std::cout << "Total Benchmark Time: " << std::fixed << std::setprecision(2) << benchmarkTimer << " s" << std::endl;
				const double avgFps = samples.size() / benchmarkTimer;
				std::cout << "Average FPS:          " << std::fixed << std::setprecision(1) << avgFps << std::endl;

			// Aggregate & sort metrics
			std::vector<SystemMetric> sortedMetrics;
			sortedMetrics.reserve(SYS_COUNT);
			uint64_t totalAllNanos = 0;
			for (size_t i = 0; i < SYS_COUNT; i++) {
				sortedMetrics.push_back(metrics[i]);
				totalAllNanos += metrics[i].totalNanos;
			}

			std::sort(sortedMetrics.begin(), sortedMetrics.end(), [](const SystemMetric &a, const SystemMetric &b) {
				return a.totalNanos > b.totalNanos;
			});

			std::cout << "\n--- RANKED SYSTEM PROCESSING FOOTPRINT ---" << std::endl;
			std::cout << std::left << std::setw(32) << "System / Component"
					  << std::right << std::setw(12) << "Total (ms)"
					  << std::setw(12) << "Avg (ms)"
					  << std::setw(12) << "Max (ms)"
					  << std::setw(10) << "% CPU" << std::endl;
			std::cout << std::string(78, '-') << std::endl;

			for (const auto &m : sortedMetrics) {
				if (m.sampleCount == 0) continue;
				const double totalMs = static_cast<double>(m.totalNanos) / 1.0e6;
				const double avgMs = (static_cast<double>(m.totalNanos) / m.sampleCount) / 1.0e6;
				const double maxMs = static_cast<double>(m.maxNanos) / 1.0e6;
				const double pct = totalAllNanos > 0 ? (static_cast<double>(m.totalNanos) / totalAllNanos * 100.0) : 0.0;

				std::cout << std::left << std::setw(32) << m.name
						  << std::right << std::setw(12) << std::fixed << std::setprecision(2) << totalMs
						  << std::setw(12) << std::setprecision(3) << avgMs
						  << std::setw(12) << std::setprecision(3) << maxMs
						  << std::setw(9) << std::setprecision(1) << pct << "%" << std::endl;
			}

			std::cout << "\n--- ENTITY & COMPONENT POPULATION METRICS ---" << std::endl;
			size_t maxEnt = 0, avgEnt = 0;
			size_t maxBul = 0, avgBul = 0;
			size_t maxCol = 0, avgCol = 0;
			size_t maxRen = 0, avgRen = 0;
			for (const auto &s : samples) {
				maxEnt = std::max(maxEnt, s.totalEntities);
				avgEnt += s.totalEntities;
				maxBul = std::max(maxBul, s.bulletCount);
				avgBul += s.bulletCount;
				maxCol = std::max(maxCol, s.collisionBodyCount);
				avgCol += s.collisionBodyCount;
				maxRen = std::max(maxRen, s.renderBodyCount);
				avgRen += s.renderBodyCount;
			}
			avgEnt /= samples.size();
			avgBul /= samples.size();
			avgCol /= samples.size();
			avgRen /= samples.size();

			std::cout << "Total Entities:   Avg = " << std::setw(5) << avgEnt << " | Max = " << maxEnt << std::endl;
			std::cout << "tag::Bullet:      Avg = " << std::setw(5) << avgBul << " | Max = " << maxBul << std::endl;
			std::cout << "CollisionBody:    Avg = " << std::setw(5) << avgCol << " | Max = " << maxCol << std::endl;
			std::cout << "RenderBody:       Avg = " << std::setw(5) << avgRen << " | Max = " << maxRen << std::endl;

			const size_t numFrames = samples.size() > 0 ? samples.size() : 1;
			std::cout << "\n--- COLLISION SUB-SYSTEM EMPIRICAL BREAKDOWN (PER FRAME) ---" << std::endl;
			std::cout << "testPair Invocations:          " << (g_collisionDiagnosticStats.testPairCalls / numFrames) << std::endl;
			std::cout << "  - Distance Rejects:          " << (g_collisionDiagnosticStats.distanceRejects / numFrames) << " (" 
			          << (g_collisionDiagnosticStats.testPairCalls > 0 ? (g_collisionDiagnosticStats.distanceRejects * 100.0 / g_collisionDiagnosticStats.testPairCalls) : 0.0) << "%)" << std::endl;
			std::cout << "  - Interval Overlaps:         " << (g_collisionDiagnosticStats.broadphaseIntervalPasses / numFrames) << std::endl;
			std::cout << "sweepSphereAgainstMesh Calls:  " << (g_collisionDiagnosticStats.sweepSphereCalls / numFrames) << std::endl;
			std::cout << "  - BVH Nodes Visited:         " << (g_collisionDiagnosticStats.bvhNodesVisited / numFrames) << std::endl;
			std::cout << "  - BVH Surface Hits:          " << (g_collisionDiagnosticStats.bvhSurfaceHits / numFrames) << std::endl;
			std::cout << "isPointInsideMesh Calls:       " << (g_collisionDiagnosticStats.pointInsideMeshCalls / numFrames) << std::endl;
			std::cout << "  - Local AABB Rejects:        " << (g_collisionDiagnosticStats.pointInsideMeshAabbRejects / numFrames) << std::endl;
			std::cout << "  - Full Triangle Loops Run:   " << (g_collisionDiagnosticStats.pointInsideMeshLoops / numFrames) << std::endl;
			std::cout << "  - Triangles Evaluated:       " << (g_collisionDiagnosticStats.pointInsideMeshTrianglesEvaluated / numFrames) << std::endl;
			const double pInsideMs = (static_cast<double>(g_collisionDiagnosticStats.pointInsideMeshTotalNanos) / numFrames) / 1.0e6;
			const double sweepMs = (static_cast<double>(g_collisionDiagnosticStats.sweepSphereTotalNanos) / numFrames) / 1.0e6;
			std::cout << "Avg Time in isPointInsideMesh: " << std::fixed << std::setprecision(3) << pInsideMs << " ms / frame" << std::endl;
			std::cout << "Avg Time in sweepSphere (all): " << std::fixed << std::setprecision(3) << sweepMs << " ms / frame" << std::endl;
			std::cout << "=================================================================================\n" << std::endl;

			samples.clear();
			}
			std::cout << std::flush;
			break; // Auto-close after benchmarking report
		}
	}

	context.soundManager.shutdown();
	context.modelManager.unloadAll();
	CloseWindow();
	return 0;
}
