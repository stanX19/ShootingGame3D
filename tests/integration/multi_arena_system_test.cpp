#include "catch2/catch_amalgamated.hpp"
#include "game_context.hpp"
#include "systems.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/identity.hpp"
#include "components/warp.hpp"
#include "components/lifetime.hpp"
#include "components/faction.hpp"
#include "components/weapon.hpp"

TEST_CASE("Multi-Arena: Cluster configuration and global bounds parsing", "[integration][arena][config]") {
	GameConfig config;
	config.init({{"game", "assets/config/game.json"}});

	CHECK(config.arenas.size() == 3);

	const config::Arena *blueBase = config.getSpawnArena(faction::Faction{faction::FAC_BLUE});
	REQUIRE(blueBase != nullptr);
	CHECK(blueBase->name == "Blue Fleet Base");
	CHECK(blueBase->type == config::Arena::Type::PEACE);
	CHECK(blueBase->faction == faction::FAC_BLUE);

	const config::Arena *battle = config.getPrimaryBattleArena();
	REQUIRE(battle != nullptr);
	CHECK(battle->name == "Sector Alpha");
	CHECK(battle->type == config::Arena::Type::BATTLE);

	CHECK(config.globalWorldBounds.min.z <= -8750.0f);
	CHECK(config.globalWorldBounds.max.z >= 8750.0f);
}

TEST_CASE("Multi-Arena: Warp eligibility authorization matrix", "[integration][arena][warp_auth]") {
	config::Arena peaceBlue;
	peaceBlue.type = config::Arena::Type::PEACE;
	peaceBlue.faction = faction::FAC_BLUE;

	config::Arena peaceRed;
	peaceRed.type = config::Arena::Type::PEACE;
	peaceRed.faction = faction::FAC_RED;

	config::Arena battleContested;
	battleContested.type = config::Arena::Type::BATTLE;
	battleContested.faction = faction::FAC_NONE;

	const faction::Faction blueFaction{faction::FAC_BLUE};
	const faction::Faction redFaction{faction::FAC_RED};

	// Blue ship permissions
	CHECK(peaceBlue.isWarpableBy(blueFaction) == true);
	CHECK(peaceRed.isWarpableBy(blueFaction) == false);
	CHECK(battleContested.isWarpableBy(blueFaction) == true);

	// Red ship permissions
	CHECK(peaceBlue.isWarpableBy(redFaction) == false);
	CHECK(peaceRed.isWarpableBy(redFaction) == true);
	CHECK(battleContested.isWarpableBy(redFaction) == true);
}

TEST_CASE("Multi-Arena: Continuous anti-tunneling boundary enforcement with prevPos", "[integration][arena][tunneling]") {
	GameContext context;
	config::Arena battle;
	battle.name = "Sector Alpha";
	battle.bounds = geometry::BBox::fromCenterSize(Vector3Zeros, Vector3{5000.0f, 3000.0f, 5000.0f});
	battle.type = config::Arena::Type::BATTLE;
	context.config.arenas = {battle};
	context.config.arena = battle;

	systems::SoftBoundary boundarySystem;

	const entt::entity ship = context.registry.create();
	context.registry.emplace<identity::tag::Spaceship>(ship);
	// Ship was inside on prev tick, but tunneled past +Z boundary (2500) to 3100 on current tick
	context.registry.emplace<physics::Position>(ship, Vector3{0.0f, 0.0f, 3100.0f}, Vector3{0.0f, 0.0f, 2400.0f});
	context.registry.emplace<physics::Velocity>(ship, Vector3{0.0f, 0.0f, 500.0f});

	boundarySystem.update(context, 0.016f);

	const auto& pos = context.registry.get<physics::Position>(ship);
	// Must be caught via prevValue and clamped back to max.z (2500.0f)
	CHECK(pos.value.z <= 2500.0f);
}

TEST_CASE("Multi-Arena: WarpStaging free flight without position clamping", "[integration][arena][warp_staging]") {
	GameContext context;
	config::Arena base;
	base.name = "Blue Base";
	base.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, -7500.0f}, Vector3{3000.0f, 1500.0f, 2500.0f});
	base.type = config::Arena::Type::PEACE;
	context.config.arenas = {base};
	context.config.arena = base;

	systems::WarpStagingSystem stagingSystem;

	const entt::entity ship = context.registry.create();
	context.registry.emplace<identity::tag::Spaceship>(ship);
	context.registry.emplace<physics::Position>(ship, Vector3{100.0f, 0.0f, -7500.0f});
	context.registry.emplace<physics::Rotation>(ship, QuaternionIdentity());
	context.registry.emplace<physics::Velocity>(ship, Vector3{10.0f, 0.0f, 0.0f});

	const geometry::BBox destBounds{{-1000.0f, -1000.0f, -1000.0f}, {1000.0f, 1000.0f, 1000.0f}};
	context.registry.emplace<warp::WarpStaging>(ship, warp::WarpStaging{base.bounds, destBounds, 20.0f});

	// Update staging system
	stagingSystem.update(context, 0.016f);

	const auto& pos = context.registry.get<physics::Position>(ship);
	// Ship must NOT be snapped to stagingBounds center or clamped if valid inside base
	CHECK(pos.value.x == 100.0f);
}

