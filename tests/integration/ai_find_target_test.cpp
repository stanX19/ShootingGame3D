#include "catch2/catch_amalgamated.hpp"
#include "game_context.hpp"
#include "components/faction.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/combat.hpp"
#include "systems.hpp"

TEST_CASE("AiFindTarget: Damaged ship prioritizes rear attacker over forward target", "[integration][ai]") {
	GameContext context;
	context.gameTime = 10.0f;

	// Red Enemy facing +Z (forward)
	const entt::entity enemy = context.registry.create();
	context.registry.emplace<faction::Faction>(enemy, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemy, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(enemy, QuaternionIdentity());
	context.registry.emplace<spaceship::MoveTarget>(enemy);
	context.registry.emplace<combat::Perception>(enemy);

	// Distant Blue ship in front at +Z = 2000m
	const entt::entity forwardShip = context.registry.create();
	context.registry.emplace<faction::Faction>(forwardShip, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(forwardShip, Vector3{0.0f, 0.0f, 2000.0f});
	context.registry.emplace<combat::tag::Targetable>(forwardShip);

	// Blue Player directly behind at -Z = -125m
	const entt::entity playerBehind = context.registry.create();
	context.registry.emplace<faction::Faction>(playerBehind, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(playerBehind, Vector3{0.0f, 0.0f, -125.0f});
	context.registry.emplace<combat::tag::Targetable>(playerBehind);

	// Player deals 150 damage to enemy from behind at gameTime = 9.5s
	auto &dc = context.registry.emplace<combat::DamageContributors>(enemy);
	dc.recordDamage(playerBehind, 150.0f, 9.5f);

	systems::AiFindTarget sysAiFindTarget;
	sysAiFindTarget.update(context, 0.016f);

	const auto *target = context.registry.try_get<spaceship::MoveTarget>(enemy);
	REQUIRE(target != nullptr);
	CHECK(target->entity == playerBehind);
}

TEST_CASE("AiFindTarget: Close rear target beats distant forward target even without damage", "[integration][ai]") {
	GameContext context;
	context.gameTime = 10.0f;

	const entt::entity enemy = context.registry.create();
	context.registry.emplace<faction::Faction>(enemy, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemy, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(enemy, QuaternionIdentity());
	context.registry.emplace<spaceship::MoveTarget>(enemy);
	context.registry.emplace<combat::Perception>(enemy);

	// Very distant ship ahead at 2500m
	const entt::entity distantShip = context.registry.create();
	context.registry.emplace<faction::Faction>(distantShip, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(distantShip, Vector3{0.0f, 0.0f, 2500.0f});
	context.registry.emplace<combat::tag::Targetable>(distantShip);

	// Close ship sitting on tail at 125m
	const entt::entity tailShip = context.registry.create();
	context.registry.emplace<faction::Faction>(tailShip, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(tailShip, Vector3{0.0f, 0.0f, -125.0f});
	context.registry.emplace<combat::tag::Targetable>(tailShip);

	systems::AiFindTarget sysAiFindTarget;
	sysAiFindTarget.update(context, 0.016f);

	const auto *target = context.registry.try_get<spaceship::MoveTarget>(enemy);
	REQUIRE(target != nullptr);
	CHECK(target->entity == tailShip);
}

TEST_CASE("AiFindTarget: Threat bonus expires after threat window", "[integration][ai]") {
	GameContext context;
	context.gameTime = 20.0f; // 10s after hit

	const entt::entity enemy = context.registry.create();
	context.registry.emplace<faction::Faction>(enemy, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemy, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(enemy, QuaternionIdentity());
	context.registry.emplace<spaceship::MoveTarget>(enemy);
	context.registry.emplace<combat::Perception>(enemy);

	// Ship A at 300m ahead
	const entt::entity shipAhead = context.registry.create();
	context.registry.emplace<faction::Faction>(shipAhead, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(shipAhead, Vector3{0.0f, 0.0f, 300.0f});
	context.registry.emplace<combat::tag::Targetable>(shipAhead);

	// Old attacker at 500m behind, hit occurred at gameTime = 10.0f (10s ago, window is 8s)
	const entt::entity oldAttacker = context.registry.create();
	context.registry.emplace<faction::Faction>(oldAttacker, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(oldAttacker, Vector3{0.0f, 0.0f, -500.0f});
	context.registry.emplace<combat::tag::Targetable>(oldAttacker);

	auto &dc = context.registry.emplace<combat::DamageContributors>(enemy);
	dc.recordDamage(oldAttacker, 100.0f, 10.0f);

	systems::AiFindTarget sysAiFindTarget;
	sysAiFindTarget.update(context, 0.016f);

	const auto *target = context.registry.try_get<spaceship::MoveTarget>(enemy);
	REQUIRE(target != nullptr);
	// Since threat expired, shipAhead (closer and ahead) wins over oldAttacker (behind and further)
	CHECK(target->entity == shipAhead);
}

TEST_CASE("AiFindTarget: Missile without perception queries faction shared targets", "[integration][ai]") {
	GameContext context;
	context.gameTime = 5.0f;

	// Red missile flying along +Z
	const entt::entity missile = context.registry.create();
	context.registry.emplace<faction::Faction>(missile, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(missile, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(missile, QuaternionIdentity());
	context.registry.emplace<spaceship::AIMoveControl>(missile, spaceship::AIMoveControl{spaceship::AIMoveControl::Type::MISSILE});
	context.registry.emplace<spaceship::MoveTarget>(missile);

	// Blue target ahead in shared radar list
	const entt::entity blueTarget = context.registry.create();
	context.registry.emplace<faction::Faction>(blueTarget, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(blueTarget, Vector3{0.0f, 0.0f, 1500.0f});
	context.registry.emplace<combat::tag::Targetable>(blueTarget);

	std::vector<combat::Perception::TargetEntry> sharedTargets{
		combat::Perception::TargetEntry{blueTarget, Vector3{0.0f, 0.0f, 1500.0f}}
	};
	context.factionManager.setTargets(faction::FAC_RED, sharedTargets);

	systems::AiFindTarget sysAiFindTarget;
	sysAiFindTarget.update(context, 0.016f);

	const auto *target = context.registry.try_get<spaceship::MoveTarget>(missile);
	REQUIRE(target != nullptr);
	CHECK(target->entity == blueTarget);
}

