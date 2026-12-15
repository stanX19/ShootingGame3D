#include "catch2/catch_amalgamated.hpp"
#include "utils/game_utils.hpp"
#include "utils/vector_rotation_utils.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/collision.hpp"
#include "components/faction.hpp"
#include "components/camera.hpp"
#include "components/spaceship.hpp"
#include "components/warp.hpp"
#include "systems.hpp"

namespace {
void ensureHeadlessWindow() {
	if (!IsWindowReady()) {
		SetConfigFlags(FLAG_WINDOW_HIDDEN);
		InitWindow(64, 64, "headless_test");
	}
}
} // namespace

TEST_CASE("getFactionSpawnBounds defines bounded volume for Blue and Red factions", "[integration][warp]") {
	ensureHeadlessWindow();
	const config::Arena arena{
		.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f}),
		.battleAxis = Vector3{0.0f, 0.0f, 1.0f}
	};

	const geometry::BBox blueBounds = systems::UnitSpawn::getFactionSpawnBounds(arena, faction::Faction{faction::FAC_BLUE});
	CHECK(blueBounds.min.x == -800.0f);
	CHECK(blueBounds.max.x == 800.0f);
	CHECK(blueBounds.min.y == -200.0f);
	CHECK(blueBounds.max.y == 200.0f);
	CHECK(blueBounds.min.z == -900.0f);
	CHECK(blueBounds.max.z == -800.0f);

	const geometry::BBox redBounds = systems::UnitSpawn::getFactionSpawnBounds(arena, faction::Faction{faction::FAC_RED});
	CHECK(redBounds.min.z == 800.0f);
	CHECK(redBounds.max.z == 900.0f);
}

TEST_CASE("calculateWarpDropPoint strictly clamps to destination bounds", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};
	const faction::Faction blueFaction{faction::FAC_BLUE};
	const geometry::BBox bounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, blueFaction);

	const Vector3 origin{0.0f, 0.0f, -1150.0f};
	const Vector3 direction{5.0f, 3.0f, 1.0f};

	const Vector3 dropPoint = systems::WarpStagingSystem::calculateWarpDropPoint(context, origin, direction, bounds, 5.0f);
	CHECK(dropPoint.x >= bounds.min.x);
	CHECK(dropPoint.x <= bounds.max.x);
	CHECK(dropPoint.y >= bounds.min.y);
	CHECK(dropPoint.y <= bounds.max.y);
	CHECK(dropPoint.z >= bounds.min.z);
	CHECK(dropPoint.z <= bounds.max.z);
}

TEST_CASE("calculateWarpDropPoint stops safely in front of obstacles without self-collision", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};
	const faction::Faction blueFaction{faction::FAC_BLUE};
	const geometry::BBox bounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, blueFaction);

	const entt::entity selfShip = context.registry.create();
	context.registry.emplace<physics::Position>(selfShip, Vector3{0.0f, 0.0f, -1150.0f});
	context.registry.emplace<collision::CollisionBody>(selfShip, collision::CollisionBody{10.0f});

	const entt::entity asteroid = context.registry.create();
	context.registry.emplace<physics::Position>(asteroid, Vector3{0.0f, 0.0f, -830.0f});
	context.registry.emplace<collision::CollisionBody>(asteroid, collision::CollisionBody{20.0f});

	const Vector3 origin{0.0f, 0.0f, -1150.0f};
	const Vector3 forward{0.0f, 0.0f, 1.0f};
	const float shipRadius = 10.0f;

	const Vector3 dropPoint = systems::WarpStagingSystem::calculateWarpDropPoint(context, origin, forward, bounds, shipRadius, 10.0f, selfShip);

	// Ray distance to asteroid center is 320. Asteroid surface is at Z = -850.
	// Safe distance should stop before the surface:
	CHECK(dropPoint.z < -850.0f);
	CHECK(dropPoint.z >= -900.0f);
}

TEST_CASE("getFactionStagingPoint places units at least 5x arena size away in deep space", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};

	const Vector3 blueStaging = game_utils::getFactionStagingPoint(context, faction::Faction{faction::FAC_BLUE});
	CHECK(blueStaging.z <= -10000.0f);

	const Vector3 redStaging = game_utils::getFactionStagingPoint(context, faction::Faction{faction::FAC_RED});
	CHECK(redStaging.z >= 10000.0f);
}

TEST_CASE("WarpSystem smoothly decelerates and cleanly exits warp at destination", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;

	const entt::entity ship = context.registry.create();
	const Vector3 dest{0.0f, 0.0f, -700.0f};
	const Vector3 dir{0.0f, 0.0f, 1.0f};

	// Position 5 units before destination; at 1000 u/s, braking constraint should cap speed
	context.registry.emplace<physics::Position>(ship, Vector3{0.0f, 0.0f, -705.0f});
	context.registry.emplace<physics::Velocity>(ship, Vector3{0.0f, 0.0f, 1000.0f});
	context.registry.emplace<warp::Warp>(ship, dest, dir, 3500.0f, 1.0f, 35.0f);
	context.registry.emplace<camera::CustomCameraPOV>(ship);

	systems::WarpSystem warpSystem;

	// Frame 1: Ship at -705 moving towards -700. Should decelerate to ~190 u/s.
	warpSystem.update(context, 0.016f);
	CHECK(context.registry.all_of<warp::Warp>(ship));
	const float brakingSpeed = Vector3Length(context.registry.get<physics::Velocity>(ship).value);
	CHECK(brakingSpeed < 500.0f);
	CHECK(brakingSpeed >= 35.0f);

	// Simulate movement crossing destination to -690
	context.registry.get<physics::Position>(ship).value = Vector3{0.0f, 0.0f, -690.0f};

	// Frame 2: Ship crossed -700. Should cleanly exit warp.
	warpSystem.update(context, 0.016f);
	CHECK_FALSE(context.registry.all_of<warp::Warp>(ship));
	CHECK_FALSE(context.registry.all_of<camera::CustomCameraPOV>(ship));

	const auto& finalPos = context.registry.get<physics::Position>(ship);
	const auto& finalVel = context.registry.get<physics::Velocity>(ship);
	CHECK(finalPos.value.z == -700.0f);
	CHECK(finalVel.value.z == 35.0f);
}

TEST_CASE("calculateWarpDropPoint defaults to wall furthest from center and uses aim tolerance", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};
	const faction::Faction blueFaction{faction::FAC_BLUE};
	const geometry::BBox blueBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, blueFaction);

	// 1. Blue defaults to rear wall (-900)
	const Vector3 blueOrigin{0.0f, 0.0f, -10000.0f};
	const Vector3 forward{0.0f, 0.0f, 1.0f};
	const Vector3 blueDrop = systems::WarpStagingSystem::calculateWarpDropPoint(context, blueOrigin, forward, blueBounds, 10.0f);
	CHECK(blueDrop.z == -900.0f);

	// 2. Red defaults to rear wall (+900)
	const faction::Faction redFaction{faction::FAC_RED};
	const geometry::BBox redBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, redFaction);
	const Vector3 redOrigin{0.0f, 0.0f, 10000.0f};
	const Vector3 backward{0.0f, 0.0f, -1.0f};
	const Vector3 redDrop = systems::WarpStagingSystem::calculateWarpDropPoint(context, redOrigin, backward, redBounds, 10.0f);
	CHECK(redDrop.z == 900.0f);

	// 3. Aim tolerance: an obstacle slightly offset (x=70, radius=50) would be missed by direct ray (x=0),
	// but hit by aim tolerance (radius + 80 = 130 > 70).
	const entt::entity asteroid = context.registry.create();
	context.registry.emplace<physics::Position>(asteroid, Vector3{70.0f, 0.0f, -800.0f});
	context.registry.emplace<collision::CollisionBody>(asteroid, collision::CollisionBody{50.0f});

	const Vector3 aimedDrop = systems::WarpStagingSystem::calculateWarpDropPoint(context, blueOrigin, forward, blueBounds, 10.0f);
	CHECK(aimedDrop.z < -800.0f);
}

TEST_CASE("calculateWarpDropPoint respects corner and top-mid aim in presence of staging entities", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};
	const faction::Faction blueFaction{faction::FAC_BLUE};
	const geometry::BBox blueBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, blueFaction);
	const geometry::BBox stagingBounds = systems::UnitSpawn::getFactionStagingBounds(context.config.arena, blueFaction);

	const entt::entity playerShip = context.registry.create();
	const Vector3 origin{0.0f, 0.0f, -10000.0f};

	// 1. Mounted turret entity 5 units in front of player
	const entt::entity turret = context.registry.create();
	context.registry.emplace<physics::Position>(turret, Vector3{0.0f, 2.0f, -9995.0f});
	context.registry.emplace<collision::CollisionBody>(turret, collision::CollisionBody{1.0f});

	// 2. Neighboring friendly unit in staging area
	const entt::entity stagingFriend = context.registry.create();
	context.registry.emplace<physics::Position>(stagingFriend, Vector3{50.0f, 0.0f, -9980.0f});
	context.registry.emplace<collision::CollisionBody>(stagingFriend, collision::CollisionBody{5.0f});
	context.registry.emplace<warp::WarpStaging>(stagingFriend, warp::WarpStaging{stagingBounds, blueBounds});

	// Corner aim test: aim at (800, 200, -900)
	const Vector3 cornerTarget{800.0f, 200.0f, -900.0f};
	const Vector3 cornerDir = Vector3Normalize(cornerTarget - origin);
	const Vector3 cornerDrop = systems::WarpStagingSystem::calculateWarpDropPoint(context, origin, cornerDir, blueBounds, 5.0f, 70.0f, playerShip);
	CHECK(cornerDrop.x == Catch::Approx(800.0f).margin(1.0f));
	CHECK(cornerDrop.y == Catch::Approx(200.0f).margin(1.0f));
	CHECK(cornerDrop.z == Catch::Approx(-900.0f).margin(1.0f));

	// Top-mid aim test: aim at (0, 200, -900)
	const Vector3 topMidTarget{0.0f, 200.0f, -900.0f};
	const Vector3 topMidDir = Vector3Normalize(topMidTarget - origin);
	const Vector3 topMidDrop = systems::WarpStagingSystem::calculateWarpDropPoint(context, origin, topMidDir, blueBounds, 5.0f, 70.0f, playerShip);
	CHECK(topMidDrop.x == Catch::Approx(0.0f).margin(1.0f));
	CHECK(topMidDrop.y == Catch::Approx(200.0f).margin(1.0f));
	CHECK(topMidDrop.z == Catch::Approx(-900.0f).margin(1.0f));
}

TEST_CASE("WarpStaging triggers warp only when aligned with destination and speed reaches threshold", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};
	systems::WarpStagingSystem stagingSystem;

	const faction::Faction blueFaction{faction::FAC_BLUE};
	const geometry::BBox stagingBounds = systems::UnitSpawn::getFactionStagingBounds(context.config.arena, blueFaction);
	const geometry::BBox destBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, blueFaction);

	const entt::entity player = context.registry.create();
	context.currentPlayer = player;
	context.registry.emplace<physics::Position>(player, Vector3{0.0f, 0.0f, -10000.0f});
	context.registry.emplace<physics::Rotation>(player, vector3ToRotation(Vector3{0.0f, 0.0f, 1.0f})); // Aimed directly at destBounds (z = -900 to -500)
	context.registry.emplace<physics::Velocity>(player, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<warp::WarpStaging>(player, warp::WarpStaging{stagingBounds, destBounds, 20.0f, 70.0f});

	// Frame 1: Aligned, but speed = 0 < 20u/s. Should NOT launch warp.
	stagingSystem.update(context, 0.016f);
	CHECK(context.registry.all_of<warp::WarpStaging>(player));
	CHECK_FALSE(context.registry.all_of<warp::Warp>(player));

	// Frame 2: Aimed away (e.g. backward), but high speed = 30u/s. Should NOT launch warp.
	context.registry.get<physics::Rotation>(player).value = vector3ToRotation(Vector3{0.0f, 0.0f, -1.0f});
	context.registry.get<physics::Velocity>(player).value = Vector3{0.0f, 0.0f, -30.0f};
	stagingSystem.update(context, 0.016f);
	CHECK(context.registry.all_of<warp::WarpStaging>(player));
	CHECK_FALSE(context.registry.all_of<warp::Warp>(player));

	// Frame 3: Aimed at destBounds AND high speed = 25u/s. Should launch warp!
	context.registry.get<physics::Rotation>(player).value = vector3ToRotation(Vector3{0.0f, 0.0f, 1.0f});
	context.registry.get<physics::Velocity>(player).value = Vector3{0.0f, 0.0f, 25.0f};
	stagingSystem.update(context, 0.016f);
	CHECK_FALSE(context.registry.all_of<warp::WarpStaging>(player));
	CHECK(context.registry.all_of<warp::Warp>(player));
}

TEST_CASE("WarpStaging cleanly overrides existing Warp component with emplace_or_replace", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};
	systems::WarpStagingSystem stagingSystem;

	const faction::Faction blueFaction{faction::FAC_BLUE};
	const geometry::BBox stagingBounds = systems::UnitSpawn::getFactionStagingBounds(context.config.arena, blueFaction);
	const geometry::BBox destBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, blueFaction);

	const entt::entity ship = context.registry.create();
	context.registry.emplace<physics::Position>(ship, Vector3{0.0f, 0.0f, -10000.0f});
	context.registry.emplace<physics::Rotation>(ship, vector3ToRotation(Vector3{0.0f, 0.0f, 1.0f}));
	context.registry.emplace<physics::Velocity>(ship, Vector3{0.0f, 0.0f, 30.0f});
	context.registry.emplace<warp::WarpStaging>(ship, warp::WarpStaging{stagingBounds, destBounds, 20.0f, 70.0f});
	context.registry.emplace<warp::Warp>(ship, warp::Warp{Vector3{0.0f, 0.0f, -9900.0f}, Vector3{0.0f, 0.0f, 1.0f}, 1000.0f});

	stagingSystem.update(context, 0.016f);
	CHECK_FALSE(context.registry.all_of<warp::WarpStaging>(ship));
	const auto *updatedWarp = context.registry.try_get<warp::Warp>(ship);
	REQUIRE(updatedWarp != nullptr);
	CHECK(updatedWarp->destination.z == Catch::Approx(-900.0f));
	CHECK(updatedWarp->maxSpeed == Catch::Approx(context.config.warp.speed));
	CHECK(updatedWarp->cruiseSpeed == Catch::Approx(30.0f));
}

TEST_CASE("WarpStaging safeDistance customizes standoff distance in front of obstacles", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};
	const faction::Faction blueFaction{faction::FAC_BLUE};
	const geometry::BBox destBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, blueFaction);

	const entt::entity asteroid = context.registry.create();
	context.registry.emplace<physics::Position>(asteroid, Vector3{0.0f, 0.0f, -730.0f});
	context.registry.emplace<collision::CollisionBody>(asteroid, collision::CollisionBody{50.0f});

	const Vector3 origin{0.0f, 0.0f, -10000.0f};
	const Vector3 forward{0.0f, 0.0f, 1.0f};
	const float shipRadius = 10.0f;

	// Reckless (safeDistance = 10.0f) vs Cautious (safeDistance = 70.0f)
	const Vector3 recklessDrop = systems::WarpStagingSystem::calculateWarpDropPoint(context, origin, forward, destBounds, shipRadius, 10.0f);
	const Vector3 cautiousDrop = systems::WarpStagingSystem::calculateWarpDropPoint(context, origin, forward, destBounds, shipRadius, 70.0f);

	CHECK(recklessDrop.z > cautiousDrop.z);
	CHECK(recklessDrop.z == Catch::Approx(-800.0f).margin(1.0f));
	CHECK(cautiousDrop.z == Catch::Approx(-860.0f).margin(1.0f));
}

TEST_CASE("WarpStaging constrains ship rotation so forward vector cannot point outside destination bounds", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};
	systems::WarpStagingSystem stagingSystem;

	const faction::Faction blueFaction{faction::FAC_BLUE};
	const geometry::BBox stagingBounds = systems::UnitSpawn::getFactionStagingBounds(context.config.arena, blueFaction);
	const geometry::BBox destBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, blueFaction);

	const entt::entity ship = context.registry.create();
	context.registry.emplace<physics::Position>(ship, Vector3{0.0f, 0.0f, -10000.0f});
	// Aim 90 degrees away to the right (x = 1, y = 0, z = 0)
	context.registry.emplace<physics::Rotation>(ship, vector3ToRotation(Vector3{1.0f, 0.0f, 0.0f}));
	context.registry.emplace<physics::Velocity>(ship, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<warp::WarpStaging>(ship, warp::WarpStaging{stagingBounds, destBounds, 20.0f, 70.0f});

	stagingSystem.update(context, 0.016f);

	// The forward vector must have been constrained so that a ray along it hits destBounds
	const Vector3 fwd = getForwardVector(context.registry.get<physics::Rotation>(ship).value);
	const Ray ray{Vector3{0.0f, 0.0f, -10000.0f}, fwd};
	const RayCollision col = GetRayCollisionBox(ray, destBounds.toRaylib());
	CHECK(col.hit);
}

TEST_CASE("launchWarp uses GameConfig warp speed and does not emplace CustomCameraPOV", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};
	context.config.warp.speed = 4200.0f;
	systems::WarpStagingSystem stagingSystem;

	const faction::Faction blueFaction{faction::FAC_BLUE};
	const geometry::BBox stagingBounds = systems::UnitSpawn::getFactionStagingBounds(context.config.arena, blueFaction);
	const geometry::BBox destBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, blueFaction);

	const entt::entity player = context.registry.create();
	context.currentPlayer = player;
	context.registry.emplace<physics::Position>(player, Vector3{0.0f, 0.0f, -10000.0f});
	context.registry.emplace<physics::Rotation>(player, vector3ToRotation(Vector3{0.0f, 0.0f, 1.0f}));
	context.registry.emplace<physics::Velocity>(player, Vector3{0.0f, 0.0f, 25.0f});
	context.registry.emplace<warp::WarpStaging>(player, warp::WarpStaging{stagingBounds, destBounds, 20.0f, 70.0f});

	stagingSystem.update(context, 0.016f);
	const auto *warpComp = context.registry.try_get<warp::Warp>(player);
	REQUIRE(warpComp != nullptr);
	CHECK(warpComp->maxSpeed == Catch::Approx(4200.0f));
	CHECK(warpComp->cruiseSpeed == Catch::Approx(25.0f));
	CHECK_FALSE(context.registry.all_of<camera::CustomCameraPOV>(player));
}

TEST_CASE("Warp inherits pre-warp speed as exit speed regardless of MaxSpeed", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{2000.0f, 2000.0f, 2000.0f});
	context.config.arena.battleAxis = Vector3{0.0f, 0.0f, 1.0f};
	systems::WarpStagingSystem stagingSystem;
	systems::WarpSystem warpSystem;

	const faction::Faction blueFaction{faction::FAC_BLUE};
	const geometry::BBox stagingBounds = systems::UnitSpawn::getFactionStagingBounds(context.config.arena, blueFaction);
	const geometry::BBox destBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, blueFaction);

	const entt::entity ship = context.registry.create();
	context.registry.emplace<physics::Position>(ship, Vector3{0.0f, 0.0f, -10000.0f});
	context.registry.emplace<physics::Rotation>(ship, vector3ToRotation(Vector3{0.0f, 0.0f, 1.0f}));
	context.registry.emplace<physics::Velocity>(ship, Vector3{0.0f, 0.0f, 120.0f});
	context.registry.emplace<spaceship::MaxSpeed>(ship, 25.0f);
	context.registry.emplace<warp::WarpStaging>(ship, warp::WarpStaging{stagingBounds, destBounds, 20.0f, 70.0f});

	stagingSystem.update(context, 0.016f);
	REQUIRE(context.registry.all_of<warp::Warp>(ship));
	CHECK(context.registry.get<warp::Warp>(ship).cruiseSpeed == Catch::Approx(120.0f));

	// Cross destination and confirm exit speed matches pre-warp speed (ignoring MaxSpeed=25)
	context.registry.get<physics::Position>(ship).value = context.registry.get<warp::Warp>(ship).destination;
	warpSystem.update(context, 0.016f);
	CHECK_FALSE(context.registry.all_of<warp::Warp>(ship));
	CHECK(Vector3Length(context.registry.get<physics::Velocity>(ship).value) == Catch::Approx(120.0f));
}

TEST_CASE("Warp starting from zero pre-warp speed reaches destination and exits at zero speed", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	systems::WarpSystem warpSystem;
	systems::EntityMovement movementSystem;

	const entt::entity ship = context.registry.create();
	context.registry.emplace<physics::Position>(ship, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Velocity>(ship, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<warp::Warp>(ship, warp::Warp(Vector3{0.0f, 0.0f, 100.0f}, Vector3{0.0f, 0.0f, 1.0f}, 1000.0f, 0.1f, 0.0f));

	for (int frame = 0; frame < 60 && context.registry.all_of<warp::Warp>(ship); ++frame) {
		warpSystem.update(context, 0.016f);
		movementSystem.update(context, 0.016f);
	}

	CHECK_FALSE(context.registry.all_of<warp::Warp>(ship));
	CHECK(context.registry.get<physics::Position>(ship).value.z == Catch::Approx(100.0f));
	CHECK(Vector3Length(context.registry.get<physics::Velocity>(ship).value) == Catch::Approx(0.0f));
}

TEST_CASE("CameraFollowPlayer scales FOV linearly based on GameConfig warp speed and fov", "[integration][warp]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.warp.speed = 3500.0f;
	context.config.warp.fov = 75.0f;
	systems::CameraFollowPlayer cameraSystem;

	const entt::entity player = context.registry.create();
	context.currentPlayer = player;
	context.registry.emplace<physics::Position>(player, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(player, vector3ToRotation(Vector3{0.0f, 0.0f, 1.0f}));
	context.registry.emplace<collision::CollisionBody>(player, collision::CollisionBody{1.0f});
	camera::emplaceUnitCameraBasic(context.registry, player);

	// 1. Rest: speed = 0 -> FOV = 45 deg
	context.registry.emplace<physics::Velocity>(player, Vector3{0.0f, 0.0f, 0.0f});
	context.mainCamera.fovy = 45.0f;
	cameraSystem.update(context, 1.0f);
	CHECK(context.mainCamera.fovy == Catch::Approx(45.0f).margin(0.1f));

	// 2. Normal flight: speed = 100 u/s -> FOV = 45.0 + 100 * (30/3500) = ~45.86 deg
	context.registry.get<physics::Velocity>(player).value = Vector3{0.0f, 0.0f, 100.0f};
	cameraSystem.update(context, 1.0f);
	CHECK(context.mainCamera.fovy == Catch::Approx(45.857f).margin(0.1f));

	// 3. Max warp speed: speed = 3500 u/s -> FOV = 75.0 deg
	context.registry.get<physics::Velocity>(player).value = Vector3{0.0f, 0.0f, 3500.0f};
	cameraSystem.update(context, 1.0f);
	CHECK(context.mainCamera.fovy == Catch::Approx(75.0f).margin(0.1f));

	// 4. Deceleration to cruise: speed = 30 u/s -> FOV = ~45.26 deg
	context.registry.get<physics::Velocity>(player).value = Vector3{0.0f, 0.0f, 30.0f};
	cameraSystem.update(context, 1.0f);
	CHECK(context.mainCamera.fovy == Catch::Approx(45.257f).margin(0.1f));

	// 5. Extreme speed: speed = 7000 u/s -> FOV = 45.0 + 7000 * (30/3500) = 105.0 deg
	context.registry.get<physics::Velocity>(player).value = Vector3{0.0f, 0.0f, 7000.0f};
	cameraSystem.update(context, 1.0f);
	CHECK(context.mainCamera.fovy == Catch::Approx(105.0f).margin(0.1f));
}


