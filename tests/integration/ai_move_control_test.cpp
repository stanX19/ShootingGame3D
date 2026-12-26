#include "catch2/catch_amalgamated.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/collision.hpp"
#include "components/combat.hpp"
#include "components/faction.hpp"
#include "components/identity.hpp"
#include "entities.hpp"
#include "utils/vector_rotation_utils.hpp"
#include "systems.hpp"

TEST_CASE("AiMoveControl: PURSUIT_AVOIDANCE maximizes firing window by throttling down when misaligned and full throttle when aligned", "[integration][ai]") {
	GameContext context;
	const entt::entity target = context.registry.create();
	context.registry.emplace<physics::Position>(target, Vector3{0.0f, 0.0f, 500.0f});
	context.registry.emplace<physics::Velocity>(target, Vector3{0.0f, 0.0f, 0.0f});

	// Ship A: PURSUIT_AVOIDANCE facing 90 degrees away from target (misaligned/spiraling)
	const entt::entity shipA = context.registry.create();
	context.registry.emplace<physics::Position>(shipA, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(shipA, QuaternionFromAxisAngle(Vector3{0.0f, 1.0f, 0.0f}, DEG2RAD * 90.0f));
	context.registry.emplace<physics::Velocity>(shipA, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Mass>(shipA, 100.0f);
	context.registry.emplace<spaceship::Thruster>(shipA, spaceship::Thruster{2000.0f, 200.0f});
	context.registry.emplace<spaceship::MoveTarget>(shipA, target);
	context.registry.emplace<spaceship::MaxSpeed>(shipA, 50.0f);
	context.registry.emplace<collision::CollisionBody>(shipA, 2.0f);
	context.registry.emplace<spaceship::AIMoveControl>(shipA, spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);

	// Ship B: PURSUIT_AVOIDANCE facing directly at target (in firing window)
	const entt::entity shipB = context.registry.create();
	context.registry.emplace<physics::Position>(shipB, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(shipB, QuaternionIdentity());
	context.registry.emplace<physics::Velocity>(shipB, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Mass>(shipB, 100.0f);
	context.registry.emplace<spaceship::Thruster>(shipB, spaceship::Thruster{2000.0f, 200.0f});
	context.registry.emplace<spaceship::MoveTarget>(shipB, target);
	context.registry.emplace<spaceship::MaxSpeed>(shipB, 50.0f);
	context.registry.emplace<collision::CollisionBody>(shipB, 2.0f);
	context.registry.emplace<spaceship::AIMoveControl>(shipB, spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);

	systems::AiMoveControl sysAiMoveControl;
	constexpr float dt = 0.016f;
	for (int i = 0; i < 200; ++i) {
		sysAiMoveControl.update(context, dt);
		for (auto [e, v, tv] : context.registry.view<physics::Velocity, const spaceship::TargetVelocity>().each()) {
			v.value = tv.value;
		}
	}

	const auto *tVelA = context.registry.try_get<spaceship::TargetVelocity>(shipA);
	const auto *tVelB = context.registry.try_get<spaceship::TargetVelocity>(shipB);

	REQUIRE(tVelA != nullptr);
	REQUIRE(tVelB != nullptr);

	const float speedA = Vector3Length(tVelA->value);
	const float speedB = Vector3Length(tVelB->value);

	// When facing 90 degrees away, speed is cut down (~12.5 m/s) to tighten turn radius and snap nose on target
	CHECK(speedA <= 20.0f);
	// When aligned with target in firing window, speed is full pursuit (50 m/s)
	CHECK(speedB >= 45.0f);
}

TEST_CASE("AiMoveControl: PURSUIT_AVOIDANCE matches speed at close range without wild deflection", "[integration][ai]") {
	GameContext context;
	const entt::entity target = context.registry.create();
	context.registry.emplace<physics::Position>(target, Vector3{0.0f, 0.0f, 40.0f});
	context.registry.emplace<physics::Velocity>(target, Vector3{0.0f, 0.0f, 20.0f});

	const entt::entity pursuer = context.registry.create();
	context.registry.emplace<physics::Position>(pursuer, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(pursuer, QuaternionIdentity());
	context.registry.emplace<physics::Velocity>(pursuer, Vector3{0.0f, 0.0f, 30.0f});
	context.registry.emplace<physics::Mass>(pursuer, 100.0f);
	context.registry.emplace<spaceship::Thruster>(pursuer, spaceship::Thruster{2000.0f, 200.0f});
	context.registry.emplace<spaceship::MoveTarget>(pursuer, target);
	context.registry.emplace<spaceship::MaxSpeed>(pursuer, 50.0f);
	context.registry.emplace<collision::CollisionBody>(pursuer, 2.0f);
	context.registry.emplace<spaceship::AIMoveControl>(pursuer, spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);

	systems::AiMoveControl sysAiMoveControl;
	constexpr float dt = 0.016f;
	for (int i = 0; i < 50; ++i) {
		sysAiMoveControl.update(context, dt);
		for (auto [e, v, tv] : context.registry.view<physics::Velocity, const spaceship::TargetVelocity>().each()) {
			v.value = tv.value;
		}
	}

	const auto *tVel = context.registry.try_get<spaceship::TargetVelocity>(pursuer);
	const auto *tRot = context.registry.try_get<spaceship::TargetRotation>(pursuer);
	REQUIRE(tVel != nullptr);
	REQUIRE(tRot != nullptr);

	const float speed = Vector3Length(tVel->value);
	CHECK(speed < 35.0f);
	CHECK(speed >= 10.0f);

	const Vector3 fwd = getForwardVector(tRot->value);
	CHECK(fwd.z > 0.85f);
}

TEST_CASE("AiMoveControl: PURSUIT_AVOIDANCE executes lateral peel-off in head-on collision course", "[integration][ai]") {
	GameContext context;
	const entt::entity target = context.registry.create();
	context.registry.emplace<physics::Position>(target, Vector3{0.0f, 0.0f, 35.0f});
	context.registry.emplace<physics::Velocity>(target, Vector3{0.0f, 0.0f, -30.0f});

	const entt::entity pursuer = context.registry.create();
	context.registry.emplace<physics::Position>(pursuer, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(pursuer, QuaternionIdentity());
	context.registry.emplace<physics::Velocity>(pursuer, Vector3{1.0f, 0.0f, 30.0f});
	context.registry.emplace<physics::Mass>(pursuer, 100.0f);
	context.registry.emplace<spaceship::Thruster>(pursuer, spaceship::Thruster{2000.0f, 300.0f});
	context.registry.emplace<spaceship::MoveTarget>(pursuer, target);
	context.registry.emplace<spaceship::MaxSpeed>(pursuer, 50.0f);
	context.registry.emplace<collision::CollisionBody>(pursuer, 2.0f);
	context.registry.emplace<spaceship::AIMoveControl>(pursuer, spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);

	systems::AiMoveControl sysAiMoveControl;
	constexpr float dt = 0.016f;
	sysAiMoveControl.update(context, dt);

	const auto *tRot = context.registry.try_get<spaceship::TargetRotation>(pursuer);
	REQUIRE(tRot != nullptr);

	const Vector3 fwd = getForwardVector(tRot->value);
	// In head-on collision course (closure 60 m/s, distance 35m), ship must steer away from direct collision axis
	CHECK((std::abs(fwd.y) > 0.15f || std::abs(fwd.x) > 0.15f));
	CHECK(fwd.z < 0.98f);
}

TEST_CASE("AiMoveControl: PURSUIT_AVOIDANCE brakes when target is stopped within standoff range", "[integration][ai]") {
	GameContext context;
	const entt::entity target = context.registry.create();
	context.registry.emplace<physics::Position>(target, Vector3{0.0f, 0.0f, 25.0f});
	context.registry.emplace<physics::Velocity>(target, Vector3{0.0f, 0.0f, 0.0f});

	const entt::entity pursuer = context.registry.create();
	context.registry.emplace<physics::Position>(pursuer, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(pursuer, QuaternionIdentity());
	context.registry.emplace<physics::Velocity>(pursuer, Vector3{0.0f, 0.0f, 20.0f});
	context.registry.emplace<physics::Mass>(pursuer, 100.0f);
	context.registry.emplace<spaceship::Thruster>(pursuer, spaceship::Thruster{2000.0f, 200.0f});
	context.registry.emplace<spaceship::MoveTarget>(pursuer, target);
	context.registry.emplace<spaceship::MaxSpeed>(pursuer, 50.0f);
	context.registry.emplace<collision::CollisionBody>(pursuer, 2.0f);
	context.registry.emplace<spaceship::AIMoveControl>(pursuer, spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);

	systems::AiMoveControl sysAiMoveControl;
	constexpr float dt = 0.016f;
	for (int i = 0; i < 60; ++i) {
		sysAiMoveControl.update(context, dt);
		for (auto [e, v, tv] : context.registry.view<physics::Velocity, const spaceship::TargetVelocity>().each()) {
			v.value = tv.value;
		}
	}

	const auto *tVel = context.registry.try_get<spaceship::TargetVelocity>(pursuer);
	REQUIRE(tVel != nullptr);

	const float speed = Vector3Length(tVel->value);
	// Actively decelerates towards 0 rather than ramming into the stopped player at 5+ m/s
	CHECK(speed < 3.0f);
}

TEST_CASE("AiMoveControl: Both factions use unified pursuit avoidance mode", "[integration][ai]") {
	GameContext context;
	const entt::entity redEntity = context.registry.create();
	context.registry.emplace<spaceship::AIMoveControl>(redEntity);
	systems::UnitSpawn::applyFactionTags(context, redEntity, faction::Faction{faction::FAC_RED}, WHITE);

	const entt::entity blueEntity = context.registry.create();
	context.registry.emplace<spaceship::AIMoveControl>(blueEntity);
	systems::UnitSpawn::applyFactionTags(context, blueEntity, faction::Faction{faction::FAC_BLUE}, WHITE);

	const auto *redMoveCtrl = context.registry.try_get<spaceship::AIMoveControl>(redEntity);
	const auto *blueMoveCtrl = context.registry.try_get<spaceship::AIMoveControl>(blueEntity);

	REQUIRE(redMoveCtrl != nullptr);
	REQUIRE(blueMoveCtrl != nullptr);

	CHECK(redMoveCtrl->value == spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);
	CHECK(blueMoveCtrl->value == spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);
}

TEST_CASE("AiMoveControl: PURSUIT_AVOIDANCE stays at full speed when HP is below 40%", "[integration][ai]") {
	GameContext context;
	const entt::entity target = context.registry.create();
	context.registry.emplace<physics::Position>(target, Vector3{0.0f, 0.0f, 25.0f});
	context.registry.emplace<physics::Velocity>(target, Vector3{0.0f, 0.0f, 0.0f});

	// Low-HP ship (35% HP) facing a stopped target within standoff range must surge to full speed
	const entt::entity lowHpShip = context.registry.create();
	context.registry.emplace<physics::Position>(lowHpShip, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(lowHpShip, QuaternionIdentity());
	context.registry.emplace<physics::Velocity>(lowHpShip, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Mass>(lowHpShip, 100.0f);
	context.registry.emplace<spaceship::Thruster>(lowHpShip, spaceship::Thruster{2000.0f, 200.0f});
	context.registry.emplace<spaceship::MoveTarget>(lowHpShip, target);
	context.registry.emplace<spaceship::MaxSpeed>(lowHpShip, 50.0f);
	context.registry.emplace<collision::CollisionBody>(lowHpShip, 2.0f);
	combat::HP lowHp(100.0f);
	lowHp.value = 35.0f;
	context.registry.emplace<combat::HP>(lowHpShip, lowHp);
	context.registry.emplace<spaceship::AIMoveControl>(lowHpShip, spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);

	// Misaligned low-HP ship (90 deg off-axis, 20% HP) also stays at full speed
	const entt::entity misalignedLowHp = context.registry.create();
	context.registry.emplace<physics::Position>(misalignedLowHp, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(misalignedLowHp, QuaternionFromAxisAngle(Vector3{0.0f, 1.0f, 0.0f}, DEG2RAD * 90.0f));
	context.registry.emplace<physics::Velocity>(misalignedLowHp, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Mass>(misalignedLowHp, 100.0f);
	context.registry.emplace<spaceship::Thruster>(misalignedLowHp, spaceship::Thruster{2000.0f, 200.0f});
	context.registry.emplace<spaceship::MoveTarget>(misalignedLowHp, target);
	context.registry.emplace<spaceship::MaxSpeed>(misalignedLowHp, 50.0f);
	context.registry.emplace<collision::CollisionBody>(misalignedLowHp, 2.0f);
	combat::HP critHp(100.0f);
	critHp.value = 20.0f;
	context.registry.emplace<combat::HP>(misalignedLowHp, critHp);
	context.registry.emplace<spaceship::AIMoveControl>(misalignedLowHp, spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);

	systems::AiMoveControl sysAiMoveControl;
	constexpr float dt = 0.016f;
	for (int i = 0; i < 200; ++i) {
		sysAiMoveControl.update(context, dt);
		for (auto [e, v, tv] : context.registry.view<physics::Velocity, const spaceship::TargetVelocity>().each()) {
			v.value = tv.value;
		}
	}

	const auto *tVelLow = context.registry.try_get<spaceship::TargetVelocity>(lowHpShip);
	const auto *tVelMisaligned = context.registry.try_get<spaceship::TargetVelocity>(misalignedLowHp);
	REQUIRE(tVelLow != nullptr);
	REQUIRE(tVelMisaligned != nullptr);
	CHECK(Vector3Length(tVelLow->value) >= 48.0f);
	CHECK(Vector3Length(tVelMisaligned->value) >= 48.0f);
}

TEST_CASE("AiMoveControl: PURSUIT_AVOIDANCE steers around asteroid obstacle along pursuit path", "[integration][ai]") {
	GameContext context;
	const entt::entity target = context.registry.create();
	context.registry.emplace<physics::Position>(target, Vector3{0.0f, 0.0f, 400.0f});
	context.registry.emplace<physics::Velocity>(target, Vector3{0.0f, 0.0f, 0.0f});

	const entt::entity asteroid = context.registry.create();
	context.registry.emplace<identity::tag::Asteroid>(asteroid);
	context.registry.emplace<physics::Position>(asteroid, Vector3{0.0f, 0.0f, 60.0f});
	context.registry.emplace<collision::CollisionBody>(asteroid, 15.0f);

	const entt::entity pursuer = context.registry.create();
	context.registry.emplace<physics::Position>(pursuer, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(pursuer, QuaternionIdentity());
	context.registry.emplace<physics::Velocity>(pursuer, Vector3{0.0f, 0.0f, 40.0f});
	context.registry.emplace<physics::Mass>(pursuer, 100.0f);
	context.registry.emplace<spaceship::Thruster>(pursuer, spaceship::Thruster{2000.0f, 200.0f});
	context.registry.emplace<spaceship::MoveTarget>(pursuer, target);
	context.registry.emplace<spaceship::MaxSpeed>(pursuer, 50.0f);
	context.registry.emplace<collision::CollisionBody>(pursuer, 2.0f);
	context.registry.emplace<spaceship::AIMoveControl>(pursuer, spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);

	systems::AiMoveControl sysAiMoveControl;
	sysAiMoveControl.update(context, 0.016f);

	const auto *tRot = context.registry.try_get<spaceship::TargetRotation>(pursuer);
	REQUIRE(tRot != nullptr);
	const Vector3 fwd = getForwardVector(tRot->value);
	CHECK((std::abs(fwd.x) > 0.15f || std::abs(fwd.y) > 0.15f));
	CHECK(fwd.z < 0.96f);
}


