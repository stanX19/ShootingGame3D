#include "includes/catch2/catch_amalgamated.hpp"
#include "systems.hpp"
#include "game_context.hpp"
#include "components/faction.hpp"
#include "components/physics.hpp"
#include "components/combat.hpp"
#include "components/spaceship.hpp"
#include "components/identity.hpp"
#include <algorithm>

namespace {

bool containsEntity(const std::vector<combat::Perception::TargetEntry> &entries, entt::entity target) {
	for (const auto &entry : entries) {
		if (entry.entity == target) {
			return true;
		}
	}
	return false;
}

} // namespace

TEST_CASE("TargetPerception: Single radar detects enemy in radar range", "[integration][perception]") {
	GameContext context;
	context.config.COMBAT_DIST = 1000;
	systems::TargetPerception perceptionSystem;

	const entt::entity ally = context.registry.create();
	context.registry.emplace<faction::Faction>(ally, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(ally, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<combat::Radar>(ally, 1000.0f);
	auto &allyPerception = context.registry.emplace<combat::Perception>(ally);

	const entt::entity enemy = context.registry.create();
	context.registry.emplace<faction::Faction>(enemy, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemy, Vector3{0.0f, 0.0f, 600.0f});
	context.registry.emplace<combat::tag::Targetable>(enemy);

	perceptionSystem.update(context, 0.016f);

	const auto *blueTargets = context.factionManager.getTargets(faction::FAC_BLUE);
	REQUIRE(blueTargets != nullptr);
	CHECK(containsEntity(*blueTargets, enemy));
	CHECK(containsEntity(allyPerception.visible, enemy));
}

TEST_CASE("TargetPerception: Shared radar datalink across distant allies", "[integration][perception]") {
	GameContext context;
	context.config.COMBAT_DIST = 1000;
	systems::TargetPerception perceptionSystem;

	const entt::entity allyRear = context.registry.create();
	context.registry.emplace<faction::Faction>(allyRear, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(allyRear, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<combat::Radar>(allyRear, 1000.0f);
	auto &rearPerception = context.registry.emplace<combat::Perception>(allyRear);

	const entt::entity allyForward = context.registry.create();
	context.registry.emplace<faction::Faction>(allyForward, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(allyForward, Vector3{0.0f, 0.0f, 4000.0f});
	context.registry.emplace<combat::Radar>(allyForward, 1000.0f);
	context.registry.emplace<combat::Perception>(allyForward);

	const entt::entity enemy = context.registry.create();
	context.registry.emplace<faction::Faction>(enemy, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemy, Vector3{0.0f, 0.0f, 4500.0f});
	context.registry.emplace<combat::tag::Targetable>(enemy);

	perceptionSystem.update(context, 0.016f);

	const auto *blueTargets = context.factionManager.getTargets(faction::FAC_BLUE);
	REQUIRE(blueTargets != nullptr);
	CHECK(containsEntity(*blueTargets, enemy));
	CHECK(containsEntity(rearPerception.visible, enemy));
}

TEST_CASE("TargetPerception: Enemy in local sight but outside radar is visible but not targetable", "[integration][perception]") {
	GameContext context;
	context.config.COMBAT_DIST = 1000;
	systems::TargetPerception perceptionSystem;

	const entt::entity ally = context.registry.create();
	context.registry.emplace<faction::Faction>(ally, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(ally, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<combat::Radar>(ally, 1000.0f);
	auto &allyPerception = context.registry.emplace<combat::Perception>(ally);

	const entt::entity enemy = context.registry.create();
	context.registry.emplace<faction::Faction>(enemy, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemy, Vector3{0.0f, 0.0f, 1300.0f});
	context.registry.emplace<combat::tag::Targetable>(enemy);

	perceptionSystem.update(context, 0.016f);

	const auto *blueTargets = context.factionManager.getTargets(faction::FAC_BLUE);
	REQUIRE(blueTargets != nullptr);
	CHECK_FALSE(containsEntity(*blueTargets, enemy));
	CHECK(containsEntity(allyPerception.visible, enemy));
}

TEST_CASE("TargetPerception: Deduplication guarantees single entry in visible", "[integration][perception]") {
	GameContext context;
	context.config.COMBAT_DIST = 1000;
	systems::TargetPerception perceptionSystem;

	const entt::entity ally = context.registry.create();
	context.registry.emplace<faction::Faction>(ally, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(ally, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<combat::Radar>(ally, 1000.0f);
	auto &allyPerception = context.registry.emplace<combat::Perception>(ally);

	const entt::entity enemy = context.registry.create();
	context.registry.emplace<faction::Faction>(enemy, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemy, Vector3{0.0f, 0.0f, 400.0f});
	context.registry.emplace<combat::tag::Targetable>(enemy);

	perceptionSystem.update(context, 0.016f);

	const auto *blueTargets = context.factionManager.getTargets(faction::FAC_BLUE);
	REQUIRE(blueTargets != nullptr);
	CHECK(containsEntity(*blueTargets, enemy));

	size_t occurrences = 0;
	for (const auto &entry : allyPerception.visible) {
		if (entry.entity == enemy) {
			occurrences++;
		}
	}
	CHECK(occurrences == 1);
}

TEST_CASE("AiFindTarget: Movement uses visible while weapon uses targetable", "[integration][perception]") {
	GameContext context;
	context.config.COMBAT_DIST = 1000;
	systems::TargetPerception perceptionSystem;
	systems::AiFindTarget findTargetSystem;

	const entt::entity ally = context.registry.create();
	context.registry.emplace<faction::Faction>(ally, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(ally, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(ally, QuaternionIdentity());
	context.registry.emplace<combat::Radar>(ally, 1000.0f);
	context.registry.emplace<combat::Perception>(ally);
	auto &moveTarget = context.registry.emplace<spaceship::MoveTarget>(ally);

	const entt::entity weapon = context.registry.create();
	context.registry.emplace<faction::Faction>(weapon, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(weapon, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(weapon, QuaternionIdentity());
	context.registry.emplace<weapon::tag::IsWeapon>(weapon);
	context.registry.emplace<weapon::tag::AIControlledAim>(weapon);
	context.registry.emplace<identity::Owner>(weapon, identity::Owner{ally});
	auto &aimTarget = context.registry.emplace<weapon::AimTarget>(weapon);

	// Case 1: Enemy beyond visual sight (2000m > 1500m)
	const entt::entity enemyBeyondSight = context.registry.create();
	context.registry.emplace<faction::Faction>(enemyBeyondSight, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemyBeyondSight, Vector3{0.0f, 0.0f, 2000.0f});
	context.registry.emplace<combat::tag::Targetable>(enemyBeyondSight);

	perceptionSystem.update(context, 0.016f);
	findTargetSystem.update(context, 0.016f);

	CHECK(moveTarget.entity == entt::entity{entt::null});
	CHECK(aimTarget.entity == entt::entity{entt::null});

	// Case 2: Enemy in optical sight (1300m <= 1500m) but outside radar (1000m)
	const entt::entity enemySightOnly = context.registry.create();
	context.registry.emplace<faction::Faction>(enemySightOnly, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemySightOnly, Vector3{0.0f, 0.0f, 1300.0f});
	context.registry.emplace<combat::tag::Targetable>(enemySightOnly);

	perceptionSystem.update(context, 0.016f);
	findTargetSystem.update(context, 0.016f);

	CHECK(moveTarget.entity == enemySightOnly);
	CHECK(aimTarget.entity == entt::entity{entt::null});

	// Case 3: Enemy in radar range (700m <= 1000m)
	const entt::entity enemyInRadar = context.registry.create();
	context.registry.emplace<faction::Faction>(enemyInRadar, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemyInRadar, Vector3{0.0f, 0.0f, 700.0f});
	context.registry.emplace<combat::tag::Targetable>(enemyInRadar);

	perceptionSystem.update(context, 0.016f);
	findTargetSystem.update(context, 0.016f);

	CHECK(moveTarget.entity == enemyInRadar);
	CHECK(aimTarget.entity == enemyInRadar);
}

TEST_CASE("AiMoveControl: Fallback to closest non-self battle arena when target is null", "[integration][perception]") {
	GameContext context;
	context.config.arenas.clear();

	config::Arena arenaFar;
	arenaFar.name = "Far Arena";
	arenaFar.type = config::Arena::Type::BATTLE;
	arenaFar.faction = faction::FAC_NONE;
	arenaFar.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 8000.0f}, Vector3{1000.0f, 1000.0f, 1000.0f});
	context.config.arenas.push_back(arenaFar);

	config::Arena arenaClose;
	arenaClose.name = "Close Arena";
	arenaClose.type = config::Arena::Type::BATTLE;
	arenaClose.faction = faction::FAC_NONE;
	arenaClose.bounds = geometry::BBox::fromCenterSize(Vector3{0.0f, 0.0f, 3000.0f}, Vector3{1000.0f, 1000.0f, 1000.0f});
	context.config.arenas.push_back(arenaClose);

	systems::AiMoveControl moveControlSystem;

	const entt::entity ship = context.registry.create();
	context.registry.emplace<faction::Faction>(ship, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(ship, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(ship, QuaternionIdentity());
	context.registry.emplace<physics::Velocity>(ship, Vector3{0.0f, 0.0f, 10.0f});
	context.registry.emplace<physics::Mass>(ship, 100.0f);
	context.registry.emplace<spaceship::Thruster>(ship, spaceship::Thruster{2000.0f, 1000.0f});
	context.registry.emplace<spaceship::MaxSpeed>(ship, 50.0f);
	context.registry.emplace<spaceship::MoveTarget>(ship, entt::null);
	context.registry.emplace<spaceship::AIMoveControl>(ship, spaceship::AIMoveControl::Type::SPACESHIP);

	moveControlSystem.update(context, 0.016f);

	const auto *tRot = context.registry.try_get<spaceship::TargetRotation>(ship);
	REQUIRE(tRot != nullptr);
	const Vector3 forward = Vector3RotateByQuaternion(Vector3UnitZ, tRot->value);
	// Ship should be steering along +Z toward the close arena at z=3000
	CHECK(forward.z > 0.8f);
}


