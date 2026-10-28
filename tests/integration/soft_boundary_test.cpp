#include "catch2/catch_amalgamated.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/identity.hpp"
#include "components/warp.hpp"
#include "systems.hpp"

TEST_CASE("Universal SoftBoundary repels and clamps AI and Player spaceships inside arena bounds", "[integration][boundary]") {
	GameContext context;
	context.config.arena.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 0.0f}, Vector3{4000.0f, 4000.0f, 4000.0f});
	systems::SoftBoundary boundarySystem;

	// 1. AI spaceship flying outward near boundary (+X)
	const entt::entity aiShip = context.registry.create();
	context.registry.emplace<identity::tag::Spaceship>(aiShip);
	context.registry.emplace<physics::Position>(aiShip, Vector3{1995.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Velocity>(aiShip, Vector3{100.0f, 0.0f, 0.0f});
	context.registry.emplace<spaceship::TargetVelocity>(aiShip, spaceship::TargetVelocity{Vector3{100.0f, 0.0f, 0.0f}});

	boundarySystem.update(context, 0.016f);

	const auto &aiPos = context.registry.get<physics::Position>(aiShip);
	const auto &aiVel = context.registry.get<physics::Velocity>(aiShip);
	const auto &aiTVel = context.registry.get<spaceship::TargetVelocity>(aiShip);

	CHECK(aiPos.value.x <= 2000.0f);
	CHECK(aiVel.value.x < 100.0f);
	CHECK(aiTVel.value.x < 100.0f);

	// 2. Player spaceship flying outward near boundary (-Z)
	const entt::entity playerShip = context.registry.create();
	context.currentPlayer = playerShip;
	context.registry.emplace<identity::tag::Spaceship>(playerShip);
	context.registry.emplace<physics::Position>(playerShip, Vector3{0.0f, 0.0f, -1998.0f});
	context.registry.emplace<physics::Velocity>(playerShip, Vector3{0.0f, 0.0f, -80.0f});
	context.registry.emplace<spaceship::TargetVelocity>(playerShip, spaceship::TargetVelocity{Vector3{0.0f, 0.0f, -80.0f}});

	boundarySystem.update(context, 0.016f);

	const auto &playerPos = context.registry.get<physics::Position>(playerShip);
	const auto &playerVel = context.registry.get<physics::Velocity>(playerShip);
	const auto &playerTVel = context.registry.get<spaceship::TargetVelocity>(playerShip);

	CHECK(playerPos.value.z >= -2000.0f);
	CHECK(playerVel.value.z > -80.0f);
	CHECK(playerTVel.value.z > -80.0f);

	// 3. Spaceship in warp staging outside arena must NOT be clamped
	const entt::entity stagingShip = context.registry.create();
	context.registry.emplace<identity::tag::Spaceship>(stagingShip);
	context.registry.emplace<physics::Position>(stagingShip, Vector3{0.0f, 0.0f, -10000.0f});
	context.registry.emplace<physics::Velocity>(stagingShip, Vector3{0.0f, 0.0f, 20.0f});
	const geometry::BBox stagingBounds{{-200.0f, -200.0f, -10200.0f}, {200.0f, 200.0f, -9800.0f}};
	const geometry::BBox destBounds{{-800.0f, -200.0f, -900.0f}, {800.0f, 200.0f, -500.0f}};
	context.registry.emplace<warp::WarpStaging>(stagingShip, warp::WarpStaging{stagingBounds, destBounds});

	boundarySystem.update(context, 0.016f);

	const auto &stagingPos = context.registry.get<physics::Position>(stagingShip);
	CHECK(stagingPos.value.z == -10000.0f);

	// 4. Spaceship in active warp jump must NOT be clamped
	const entt::entity warpShip = context.registry.create();
	context.registry.emplace<identity::tag::Spaceship>(warpShip);
	context.registry.emplace<physics::Position>(warpShip, Vector3{0.0f, 0.0f, -5000.0f});
	context.registry.emplace<physics::Velocity>(warpShip, Vector3{0.0f, 0.0f, 3500.0f});
	context.registry.emplace<warp::Warp>(warpShip, warp::Warp(Vector3{0.0f, 0.0f, -700.0f}, Vector3{0.0f, 0.0f, 1.0f}));

	boundarySystem.update(context, 0.016f);

	const auto &warpPos = context.registry.get<physics::Position>(warpShip);
	CHECK(warpPos.value.z == -5000.0f);
}
