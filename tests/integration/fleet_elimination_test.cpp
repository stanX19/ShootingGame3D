#include "catch2/catch_amalgamated.hpp"
#include "game_context.hpp"
#include "classes/game.hpp"
#include "systems.hpp"
#include "events.hpp"
#include "components/identity.hpp"
#include "components/spaceship.hpp"
#include "components/weapon.hpp"
#include "components/physics.hpp"
#include "components/collision.hpp"
#include "components/combat.hpp"
#include "components/camera.hpp"
#include "components/warp.hpp"
#include <unordered_set>

namespace {

void ensureHeadlessWindow() {
	if (!IsWindowReady()) {
		SetConfigFlags(FLAG_WINDOW_HIDDEN);
		InitWindow(64, 64, "headless_test");
	}
}

void initFullGameConfig(GameContext &context) {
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
}

} // namespace

TEST_CASE("BattleMatch: Roster generates procedural callsigns for any pilot count", "[integration][fleet]") {
	GameContext context;
	context.config.init({{"game", "assets/config/game.json"}});
	context.match.initFleetRoster(context.config);

	const auto factions = context.match.getParticipatingFactions();
	REQUIRE(factions.size() == 2);
	REQUIRE(context.match.getPilots().size() == static_cast<std::size_t>(context.config.UNIT_COUNT) * factions.size());

	const match::Pilot *local = context.match.findLocalHumanPilot();
	REQUIRE(local != nullptr);
	CHECK(local->controlMode == match::ControlMode::HUMAN);
	CHECK(local->reservesRemaining == std::max(0, context.config.shipsPerPilot - 1));
	CHECK_FALSE(local->name.empty());

	// shipsPerPilot = 1 gives 0 reserves (sudden death)
	context.config.shipsPerPilot = 1;
	context.match.initFleetRoster(context.config);
	REQUIRE(context.match.findLocalHumanPilot() != nullptr);
	CHECK(context.match.findLocalHumanPilot()->reservesRemaining == 0);

	// Verify unique non-empty handles even when roster exceeds the curated handle pool
	context.config.UNIT_COUNT = 40;
	context.match.initFleetRoster(context.config);
	std::unordered_set<std::string> seenNames;
	for (const auto &p : context.match.getPilots()) {
		CHECK_FALSE(p.name.empty());
		CHECK(seenNames.insert(p.name).second);
	}
	CHECK(seenNames.size() == context.match.getPilots().size());
}

TEST_CASE("BattleMatch: Human <-> AI switching swaps tags and preserves camera, lock, and perception", "[integration][fleet]") {
	GameContext context;
	const match::PilotId pid = context.match.addPilot("BLUE-1", faction::FAC_BLUE, match::ControlMode::HUMAN, 3);
	const entt::entity ship = context.registry.create();
	const entt::entity enemy = context.registry.create();
	context.registry.emplace<identity::PilotId>(ship, identity::PilotId{pid});
	context.match.findPilot(pid)->ship = ship;
	match::applyShipControlMode(context.registry, ship, match::ControlMode::HUMAN);

	context.registry.get<camera::UnitCamera>(ship).isAiming = true;
	context.registry.get<weapon::AimTarget>(ship).entity = enemy;
	context.registry.get<combat::Perception>(ship).visible.push_back({enemy, Vector3{10.0f, 0.0f, 0.0f}});
	context.registry.emplace_or_replace<weapon::tag::FireRequest>(ship);

	REQUIRE(context.match.setPilotControlMode(context.registry, pid, match::ControlMode::AI));
	CHECK_FALSE(context.registry.any_of<spaceship::tag::PlayerControlledMove, weapon::tag::PlayerControlledFire, weapon::tag::FireRequest>(ship));
	REQUIRE(context.registry.all_of<spaceship::AIMoveControl, spaceship::MoveTarget, weapon::tag::AIControlledFire>(ship));
	CHECK(context.registry.get<spaceship::AIMoveControl>(ship).value == spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);
	CHECK(context.registry.get<camera::UnitCamera>(ship).isAiming == true);
	CHECK(context.registry.get<weapon::AimTarget>(ship).entity == enemy);
	CHECK(context.registry.get<combat::Perception>(ship).visible.size() == 1);

	REQUIRE(context.match.setPilotControlMode(context.registry, pid, match::ControlMode::HUMAN));
	CHECK(context.registry.all_of<spaceship::tag::PlayerControlledMove, weapon::tag::PlayerControlledFire>(ship));
	CHECK_FALSE(context.registry.any_of<spaceship::AIMoveControl, spaceship::MoveTarget, weapon::tag::AIControlledFire>(ship));
	CHECK(context.registry.get<camera::UnitCamera>(ship).isAiming == true);
	CHECK(context.registry.get<weapon::AimTarget>(ship).entity == enemy);
}

TEST_CASE("KillEvent: Uses pilot callsigns and suppresses false kill toast when dead", "[integration][fleet]") {
	GameContext context;
	const match::PilotId b1 = context.match.addPilot("BLUE-1", faction::FAC_BLUE, match::ControlMode::HUMAN, 0);
	const match::PilotId r1 = context.match.addPilot("RED-1", faction::FAC_RED, match::ControlMode::AI, 3);
	context.match.setLocalHumanPilotId(b1);
	context.currentPlayer = entt::null;

	const entt::entity enemy = context.registry.create();
	context.registry.emplace<identity::tag::Spaceship>(enemy);
	context.registry.emplace<identity::PilotId>(enemy, identity::PilotId{r1});
	context.registry.emplace<faction::Faction>(enemy, faction::Faction{faction::FAC_RED});

	event::Listener listener;
	listener.handleKillEvent(event::KillEvent{
		&context,
		event::CollisionParty{entt::null, Vector3Zeros, Vector3Zeros},
		event::CollisionParty{enemy, Vector3Zeros, Vector3Zeros},
		0.016f
	});
	context.hudManager.update(0.016f, context);
	CHECK(context.hudManager.getActiveToastCount() == 0);

	const entt::entity playerShip = context.registry.create();
	context.registry.emplace<identity::tag::Spaceship>(playerShip);
	context.registry.emplace<identity::PilotId>(playerShip, identity::PilotId{b1});
	context.currentPlayer = playerShip;
	listener.handleKillEvent(event::KillEvent{
		&context,
		event::CollisionParty{playerShip, Vector3Zeros, Vector3Zeros},
		event::CollisionParty{enemy, Vector3Zeros, Vector3Zeros},
		0.016f
	});
	context.hudManager.update(0.016f, context);
	REQUIRE(context.hudManager.getActiveToastCount() == 1);
	CHECK(context.hudManager.getActiveToasts()[0].text == "Killed RED-1");
}

TEST_CASE("UnitSpawn: Non-Blue human pilot deploys hull and turrets with matching faction", "[integration][fleet]") {
	ensureHeadlessWindow();
	GameContext context;
	initFullGameConfig(context);
	const match::PilotId redHuman = context.match.addPilot("RED-1", faction::FAC_RED, match::ControlMode::HUMAN, 3);
	context.match.setLocalHumanPilotId(redHuman);

	systems::UnitSpawn spawner;
	spawner.deployInitialFleet(context);

	const entt::entity ship = context.match.findPilot(redHuman)->ship;
	REQUIRE(context.registry.valid(ship));
	CHECK(context.registry.get<faction::Faction>(ship).value == faction::FAC_RED);

	int turretCount = 0;
	for (const auto [turretEntity, parent, fac] : context.registry.view<const weapon::WeaponParent, const faction::Faction>().each()) {
		if (parent.parent != ship)
			continue;
		CHECK(fac.value == faction::FAC_RED);
		turretCount++;
	}
	CHECK(turretCount > 0);
}

TEST_CASE("CameraFollowPlayer: Enters free-orbit spectate at 0 reserves and cycles allies", "[integration][fleet][spectator]") {
	ensureHeadlessWindow();
	GameContext context;
	context.mainCamera.position = Vector3{0.0f, 1.0f, 4.0f};
	context.mainCamera.target = Vector3Zeros;
	context.mainCamera.up = Vector3{0.0f, 1.0f, 0.0f};
	context.mainCamera.fovy = 45.0f;
	context.mainCamera.projection = CAMERA_PERSPECTIVE;
	const match::PilotId p1 = context.match.addPilot("BLUE-1", faction::FAC_BLUE, match::ControlMode::HUMAN, 0);
	const match::PilotId p2 = context.match.addPilot("BLUE-2", faction::FAC_BLUE, match::ControlMode::AI, 3);
	const match::PilotId p3 = context.match.addPilot("BLUE-3", faction::FAC_BLUE, match::ControlMode::AI, 3);
	context.match.setLocalHumanPilotId(p1);

	const entt::entity ship1 = context.registry.create();
	const entt::entity ship2 = context.registry.create();
	const entt::entity ship3 = context.registry.create();
	context.registry.emplace<combat::HP>(ship1, 0.0f);
	context.registry.emplace<physics::Position>(ship1, Vector3Zeros);
	context.registry.emplace<physics::Position>(ship2, Vector3{100.0f, 0.0f, 0.0f});
	context.registry.emplace<collision::CollisionBody>(ship2, collision::CollisionBody{2.0f});
	context.registry.emplace<physics::Position>(ship3, Vector3{-100.0f, 0.0f, 0.0f});

	context.match.findPilot(p1)->ship = ship1;
	context.match.findPilot(p2)->ship = ship2;
	context.match.findPilot(p3)->ship = ship3;
	context.currentPlayer = ship1;
	context.match.start();

	systems::HpCleanup hpCleanup;
	systems::UnitSpawn spawner;
	systems::CameraFollowPlayer cameraSystem;

	hpCleanup.update(context, 0.016f);
	spawner.update(context, 0.016f);
	cameraSystem.update(context, 1.0f);

	CHECK((context.currentPlayer == entt::null));
	CHECK(context.match.spectateTarget == ship2);
	const Vector3 posBefore = context.mainCamera.position;
	cameraSystem.applySpectatorOrbitDelta(1.2f, 0.2f, 0.0f);
	cameraSystem.update(context, 1.0f);
	CHECK(Vector3Distance(posBefore, context.mainCamera.position) > 5.0f);
	CHECK(Vector3Distance(context.mainCamera.target, Vector3{100.0f, 0.0f, 0.0f}) < 1.0f);

	cameraSystem.cycleSpectateTarget(context, 1);
	CHECK(context.match.spectateTarget == ship3);
	context.registry.destroy(ship3);
	cameraSystem.update(context, 0.016f);
	CHECK(context.match.spectateTarget == ship2);
}

TEST_CASE("UnitSpawn: Per-pilot reserves deduct only on replacement and warp counts as active", "[integration][fleet]") {
	ensureHeadlessWindow();
	GameContext context;
	initFullGameConfig(context);
	context.match.initFleetRoster(context.config);

	systems::UnitSpawn spawner;
	spawner.deployInitialFleet(context);

	const match::FactionFleetStatus blueStart =
		context.match.getFactionFleetStatus(context.registry, faction::FAC_BLUE);
	const match::FactionFleetStatus redStart =
		context.match.getFactionFleetStatus(context.registry, faction::FAC_RED);

	const int expectedReservesPerPilot = std::max(0, context.config.shipsPerPilot - 1);
	CHECK(blueStart.activeShips == context.config.UNIT_COUNT);
	CHECK(blueStart.totalReserves == context.config.UNIT_COUNT * expectedReservesPerPilot);
	CHECK(redStart.activeShips == context.config.UNIT_COUNT);
	CHECK(redStart.totalReserves == context.config.UNIT_COUNT * expectedReservesPerPilot);

	match::Pilot *local = context.match.findLocalHumanPilot();
	REQUIRE(local != nullptr);
	REQUIRE(context.registry.all_of<warp::WarpStaging>(local->ship));

	const float respawnDelay = context.config.playerRespawnDelay;
	const int startReserves = local->reservesRemaining;
	for (int i = 0; i < startReserves; ++i) {
		context.registry.destroy(local->ship);
		spawner.update(context, respawnDelay * 0.5f);
		CHECK_FALSE(context.registry.valid(local->ship));
		spawner.update(context, respawnDelay * 0.6f);
		REQUIRE(context.registry.valid(local->ship));
		CHECK(local->reservesRemaining == startReserves - (i + 1));
	}

	context.registry.destroy(local->ship);
	spawner.update(context, respawnDelay + 1.0f);
	CHECK_FALSE(context.registry.valid(local->ship));
	CHECK(local->reservesRemaining == 0);
}

TEST_CASE("BattleMatch: Pre-match safety, victory, defeat, and draw", "[integration][fleet]") {
	GameContext context;
	const match::PilotId b1 = context.match.addPilot("BLUE-1", faction::FAC_BLUE, match::ControlMode::HUMAN, 0);
	const match::PilotId r1 = context.match.addPilot("RED-1", faction::FAC_RED, match::ControlMode::AI, 0);
	context.match.setLocalHumanPilotId(b1);

	context.match.evaluateElimination(context.registry, 1.0f);
	CHECK_FALSE(context.match.isOver());

	const entt::entity blueShip = context.registry.create();
	const entt::entity redShip = context.registry.create();
	context.match.findPilot(b1)->ship = blueShip;
	context.match.findPilot(r1)->ship = redShip;
	context.match.start();

	context.match.evaluateElimination(context.registry, 2.0f);
	CHECK_FALSE(context.match.isOver());

	context.registry.destroy(redShip);
	context.match.evaluateElimination(context.registry, 3.0f);
	CHECK(context.match.isOver());
	CHECK(context.match.winnerFaction == faction::FAC_BLUE);
	CHECK(context.match.getOutcomeForFaction(faction::FAC_BLUE) == match::Outcome::VICTORY);
	CHECK(context.match.getOutcomeForFaction(faction::FAC_RED) == match::Outcome::DEFEAT);

	context.match.reset();
	context.match.addPilot("BLUE-1", faction::FAC_BLUE, match::ControlMode::HUMAN, 0);
	context.match.addPilot("RED-1", faction::FAC_RED, match::ControlMode::AI, 0);
	context.match.start();
	context.match.evaluateElimination(context.registry, 4.0f);
	CHECK(context.match.isOver());
	CHECK(context.match.winnerFaction == faction::FAC_NONE);
	CHECK(context.match.getOutcomeForFaction(faction::FAC_BLUE) == match::Outcome::DRAW);
}

TEST_CASE("Game::reset: Synchronizes rendering camera immediately for same-frame Rematch render", "[integration][fleet]") {
	ensureHeadlessWindow();
	GameContext context;
	initFullGameConfig(context);
	Game game(context);
	game.reset();

	const Camera3D &renderCam = context.hudManager.getRenderingCamera();
	CHECK(renderCam.fovy > 1.0f);
	CHECK(Vector3Length(renderCam.up) > 0.5f);
}

TEST_CASE("WarpStaging: Dismisses staging toast when local human enters autopilot or dies", "[integration][fleet]") {
	GameContext context;
	const match::PilotId pid = context.match.addPilot("BLUE-1", faction::FAC_BLUE, match::ControlMode::HUMAN, 0);
	context.match.setLocalHumanPilotId(pid);

	const entt::entity ship = context.registry.create();
	context.registry.emplace<identity::PilotId>(ship, identity::PilotId{pid});
	context.registry.emplace<physics::Position>(ship, Vector3{0.0f, 0.0f, -1000.0f});
	context.registry.emplace<physics::Rotation>(ship, QuaternionIdentity());
	context.registry.emplace<physics::Velocity>(ship, Vector3Zeros);
	const geometry::BBox baseBounds{Vector3{-100.0f, -100.0f, -1100.0f}, Vector3{100.0f, 100.0f, -900.0f}};
	const geometry::BBox destBounds{Vector3{-500.0f, -500.0f, -500.0f}, Vector3{500.0f, 500.0f, 500.0f}};
	context.registry.emplace<warp::WarpStaging>(ship, warp::WarpStaging{baseBounds, destBounds, 20.0f});
	context.match.findPilot(pid)->ship = ship;
	context.currentPlayer = ship;
	match::applyShipControlMode(context.registry, ship, match::ControlMode::HUMAN);

	systems::WarpStagingSystem warpStaging;
	warpStaging.update(context, 0.016f);
	context.hudManager.update(0.016f, context);
	CHECK(context.hudManager.getActiveToastCount() == 1);

	REQUIRE(context.match.setPilotControlMode(context.registry, pid, match::ControlMode::AI));
	warpStaging.update(context, 0.016f);
	context.hudManager.update(0.016f, context);
	CHECK(context.hudManager.getActiveToastCount() == 0);

	REQUIRE(context.match.setPilotControlMode(context.registry, pid, match::ControlMode::HUMAN));
	warpStaging.update(context, 0.016f);
	context.hudManager.update(0.016f, context);
	CHECK(context.hudManager.getActiveToastCount() == 1);

	// Rematch / hudManager.reset() clears toasts: staging must recreate prompt when updateToastText returns false
	context.hudManager.reset();
	warpStaging.update(context, 0.016f);
	context.hudManager.update(0.016f, context);
	CHECK(context.hudManager.getActiveToastCount() == 1);

	context.registry.destroy(ship);
	context.currentPlayer = entt::null;
	warpStaging.update(context, 0.016f);
	context.hudManager.update(0.016f, context);
	CHECK(context.hudManager.getActiveToastCount() == 0);
}

TEST_CASE("UnitSpawn: Clears dead local pilot state post-match without respawning", "[integration][fleet]") {
	GameContext context;
	const match::PilotId b1 = context.match.addPilot("BLUE-1", faction::FAC_BLUE, match::ControlMode::HUMAN, 3);
	context.match.addPilot("RED-1", faction::FAC_RED, match::ControlMode::AI, 0);
	context.match.setLocalHumanPilotId(b1);

	const entt::entity blueShip = context.registry.create();
	context.match.findPilot(b1)->ship = blueShip;
	context.currentPlayer = blueShip;
	context.match.start();
	context.match.evaluateElimination(context.registry, 10.0f);
	REQUIRE(context.match.isOver());

	context.registry.destroy(blueShip);
	systems::UnitSpawn spawner;
	spawner.update(context, context.config.playerRespawnDelay + 1.0f);
	CHECK((context.match.findPilot(b1)->ship == entt::null));
	CHECK((context.currentPlayer == entt::null));
	CHECK(context.match.findPilot(b1)->reservesRemaining == 3);
}

TEST_CASE("BattleMatch: Records pilot K/D/A and hostile damage dealt while ignoring friendly fire", "[integration][fleet]") {
	GameContext context;
	event::utils::hookAllListeners(context);
	context.gameTime = 5.0f;

	const match::PilotId b1 = context.match.addPilot("BLUE-1", faction::FAC_BLUE, match::ControlMode::HUMAN, 3);
	const match::PilotId b2 = context.match.addPilot("BLUE-2", faction::FAC_BLUE, match::ControlMode::AI, 3);
	const match::PilotId r1 = context.match.addPilot("RED-1", faction::FAC_RED, match::ControlMode::AI, 3);
	context.match.setLocalHumanPilotId(b1);

	auto makeShip = [&](match::PilotId pid, faction::FacVal fac) {
		const entt::entity e = context.registry.create();
		context.registry.emplace<identity::tag::Spaceship>(e);
		context.registry.emplace<identity::PilotId>(e, identity::PilotId{pid});
		context.registry.emplace<faction::Faction>(e, faction::Faction{fac});
		context.registry.emplace<combat::HP>(e, 100.0f);
		context.match.findPilot(pid)->ship = e;
		return e;
	};
	const entt::entity b1Ship = makeShip(b1, faction::FAC_BLUE);
	const entt::entity b2Ship = makeShip(b2, faction::FAC_BLUE);
	const entt::entity r1Ship = makeShip(r1, faction::FAC_RED);
	context.currentPlayer = b1Ship;

	auto makeShot = [&](entt::entity owner, float dmg) {
		const entt::entity p = context.registry.create();
		context.registry.emplace<identity::Owner>(p, identity::Owner{owner});
		context.registry.emplace<combat::Damage>(p, combat::Damage{dmg});
		return p;
	};

	// Friendly fire: BLUE-1 hits BLUE-2 -> must not add damageDealt
	const entt::entity ffShot = makeShot(b1Ship, 50.0f);
	event::Listener::handleCollisionEvent(event::CollisionEvent{
		&context,
		event::CollisionParty{ffShot, Vector3Zeros, Vector3Zeros},
		event::CollisionParty{b2Ship, Vector3Zeros, Vector3Zeros},
		0.016f, 1.0f
	});
	CHECK(context.match.findPilot(b1)->damageDealt == Catch::Approx(0.0f));

	// BLUE-2 deals 40 dmg to RED-1 (assist contribution), then BLUE-1 deals 75 dmg killing RED-1
	const entt::entity assistShot = makeShot(b2Ship, 40.0f);
	event::Listener::handleCollisionEvent(event::CollisionEvent{
		&context,
		event::CollisionParty{assistShot, Vector3Zeros, Vector3Zeros},
		event::CollisionParty{r1Ship, Vector3Zeros, Vector3Zeros},
		0.016f, 1.0f
	});
	const entt::entity killShot = makeShot(b1Ship, 75.0f);
	event::Listener::handleCollisionEvent(event::CollisionEvent{
		&context,
		event::CollisionParty{killShot, Vector3Zeros, Vector3Zeros},
		event::CollisionParty{r1Ship, Vector3Zeros, Vector3Zeros},
		0.016f, 1.0f
	});
	context.dispatcher.update();

	CHECK(context.match.findPilot(b1)->damageDealt == Catch::Approx(75.0f));
	CHECK(context.match.findPilot(b2)->damageDealt == Catch::Approx(40.0f));
	CHECK(context.match.findPilot(b1)->kills == 1);
	CHECK(context.match.findPilot(b1)->assists == 0);
	CHECK(context.match.findPilot(b2)->kills == 0);
	CHECK(context.match.findPilot(b2)->assists == 1);
	CHECK(context.match.findPilot(r1)->deaths == 1);

	// Friendly-fire kill: BLUE-1 kills BLUE-2 -> BLUE-2 gets death, BLUE-1 gets 0 extra kills
	const entt::entity ffKill = makeShot(b1Ship, 100.0f);
	event::Listener::handleCollisionEvent(event::CollisionEvent{
		&context,
		event::CollisionParty{ffKill, Vector3Zeros, Vector3Zeros},
		event::CollisionParty{b2Ship, Vector3Zeros, Vector3Zeros},
		0.016f, 1.0f
	});
	context.dispatcher.update();

	CHECK(context.match.findPilot(b2)->deaths == 1);
	CHECK(context.match.findPilot(b1)->kills == 1);
	CHECK(context.match.findPilot(b1)->damageDealt == Catch::Approx(75.0f));
}
