#include "catch2/catch_amalgamated.hpp"
#include "game_context.hpp"
#include "events.hpp"
#include "components/physics.hpp"
#include "components/collision.hpp"
#include "components/combat.hpp"

TEST_CASE("Collision: Fatal impact resolves as inelastic momentum transfer without radius hack", "[integration][collision][physics]")
{
	GameContext context;
	context.config.physics.collisionElasticity = 0.5f;

	event::Listener listener;
	event::utils::hookAllListeners(context);

	// Heavy ship (mass 1000, speed 100 along X, fatal damage 500)
	const entt::entity heavy = context.registry.create();
	context.registry.emplace<physics::Position>(heavy, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Velocity>(heavy, Vector3{100.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Mass>(heavy, 1000.0f);
	context.registry.emplace<combat::HP>(heavy, combat::HP{1000.0f});
	context.registry.emplace<combat::Damage>(heavy, 500.0f);
	context.registry.emplace<collision::CollisionBody>(heavy, 10.0f);

	// Light ship (mass 10, stationary, HP 50, radius 9.0)
	// Note: 9.0 * 1.2 = 10.8 > 10.0, so the old radius * 1.2 hack failed for this pair.
	const entt::entity light = context.registry.create();
	context.registry.emplace<physics::Position>(light, Vector3{18.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Velocity>(light, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Mass>(light, 10.0f);
	context.registry.emplace<combat::HP>(light, combat::HP{50.0f});
	context.registry.emplace<combat::Damage>(light, 0.0f);
	context.registry.emplace<collision::CollisionBody>(light, 9.0f);

	event::CollisionParty partyA{heavy, Vector3{0.0f, 0.0f, 0.0f}, Vector3{100.0f, 0.0f, 0.0f}};
	event::CollisionParty partyB{light, Vector3{18.0f, 0.0f, 0.0f}, Vector3{0.0f, 0.0f, 0.0f}};
	event::CollisionEvent colEvt{&context, partyA, partyB, 0.016f, 1.0f};

	listener.handleCollisionEvent(colEvt);
	context.dispatcher.update();

	// Verify light ship died
	const auto &lightHp = context.registry.get<combat::HP>(light);
	REQUIRE(lightHp.value <= 0.0f);

	// Inelastic collision: light should inherit momentum and accelerate to ~99 m/s
	const auto &lightVel = context.registry.get<physics::Velocity>(light);
	CHECK(lightVel.value.x > 90.0f);
	CHECK(lightVel.value.x <= 100.0f);

	// Heavy ship experiences slight deceleration (~99 m/s)
	const auto &heavyVel = context.registry.get<physics::Velocity>(heavy);
	CHECK(heavyVel.value.x < 100.0f);
	CHECK(heavyVel.value.x > 95.0f);
}

TEST_CASE("Collision: Mutual fatal crash between equal mass ships stops both along normal", "[integration][collision][physics]")
{
	GameContext context;
	context.config.physics.collisionElasticity = 0.8f;

	event::Listener listener;
	event::utils::hookAllListeners(context);

	const entt::entity shipA = context.registry.create();
	context.registry.emplace<physics::Position>(shipA, Vector3{-5.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Velocity>(shipA, Vector3{50.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Mass>(shipA, 100.0f);
	context.registry.emplace<combat::HP>(shipA, combat::HP{50.0f});
	context.registry.emplace<combat::Damage>(shipA, 200.0f);
	context.registry.emplace<collision::CollisionBody>(shipA, 5.0f);

	const entt::entity shipB = context.registry.create();
	context.registry.emplace<physics::Position>(shipB, Vector3{5.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Velocity>(shipB, Vector3{-50.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Mass>(shipB, 100.0f);
	context.registry.emplace<combat::HP>(shipB, combat::HP{50.0f});
	context.registry.emplace<combat::Damage>(shipB, 200.0f);
	context.registry.emplace<collision::CollisionBody>(shipB, 5.0f);

	event::CollisionParty partyA{shipA, Vector3{-5.0f, 0.0f, 0.0f}, Vector3{50.0f, 0.0f, 0.0f}};
	event::CollisionParty partyB{shipB, Vector3{5.0f, 0.0f, 0.0f}, Vector3{-50.0f, 0.0f, 0.0f}};
	event::CollisionEvent colEvt{&context, partyA, partyB, 0.016f, 1.0f};

	listener.handleCollisionEvent(colEvt);
	context.dispatcher.update();

	REQUIRE(context.registry.get<combat::HP>(shipA).value <= 0.0f);
	REQUIRE(context.registry.get<combat::HP>(shipB).value <= 0.0f);

	// Both should have crumpled to near zero velocity along normal
	const auto &velA = context.registry.get<physics::Velocity>(shipA);
	const auto &velB = context.registry.get<physics::Velocity>(shipB);
	CHECK(std::abs(velA.value.x) < 5.0f);
	CHECK(std::abs(velB.value.x) < 5.0f);
}
