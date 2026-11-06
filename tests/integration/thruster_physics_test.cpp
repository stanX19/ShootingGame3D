#include "catch2/catch_amalgamated.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/faction.hpp"
#include "entities.hpp"
#include "entities/unit.hpp"
#include "utils/vector_rotation_utils.hpp"
#include "systems.hpp"

namespace {
void ensureHeadlessWindow() {
	if (!IsWindowReady()) {
		SetConfigFlags(FLAG_WINDOW_HIDDEN);
		InitWindow(64, 64, "headless_test");
	}
}
} // namespace

TEST_CASE("Thruster: Spawn derivation sets forces from maxSpeed and baseTurnSpeed", "[integration][thruster]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.init({
		{"units", "assets/config/units.json"},
		{"turrets", "assets/config/turrets.json"},
		{"spaceship", "assets/config/spaceships.json"},
		{"weapons", "assets/config/weapons.json"}
	});
	context.weaponRegistry.init(context.config);

	const unit::SpawnedUnit spawned = unit::spawnConfiguredUnit(context, "basic", unit::SpawnParams{});
	const entt::entity ship = spawned.entity;

	REQUIRE(context.registry.valid(ship));
	CHECK(context.registry.all_of<spaceship::Thruster>(ship));
	CHECK(context.registry.all_of<physics::Mass>(ship));

	const auto &thruster = context.registry.get<spaceship::Thruster>(ship);
	const auto &mass = context.registry.get<physics::Mass>(ship);
	const auto &maxSpeed = context.registry.get<spaceship::MaxSpeed>(ship);

	const float expectedForward = (maxSpeed.value * 0.5f) * mass.value;
	CHECK(thruster.forwardForce == Catch::Approx(expectedForward));
	CHECK(thruster.torqueForce == Catch::Approx(4.2f * mass.value));
}

TEST_CASE("Thruster: ProcessMoveRequest turn rate scales inversely with mass", "[integration][thruster]") {
	GameContext context;
	systems::ProcessMoveRequest moveRequestSystem;

	const entt::entity lightShip = context.registry.create();
	context.registry.emplace<physics::Position>(lightShip, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(lightShip, QuaternionIdentity());
	context.registry.emplace<physics::Mass>(lightShip, 100.0f);
	context.registry.emplace<spaceship::Thruster>(lightShip, spaceship::Thruster{1000.0f, 200.0f});

	const entt::entity heavyShip = context.registry.create();
	context.registry.emplace<physics::Position>(heavyShip, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<physics::Rotation>(heavyShip, QuaternionIdentity());
	context.registry.emplace<physics::Mass>(heavyShip, 200.0f);
	context.registry.emplace<spaceship::Thruster>(heavyShip, spaceship::Thruster{1000.0f, 200.0f});

	const Quaternion targetRot = QuaternionFromAxisAngle(Vector3UnitY, DEG2RAD * 90.0f);
	context.registry.emplace<spaceship::TargetRotation>(lightShip, spaceship::TargetRotation{targetRot});
	context.registry.emplace<spaceship::TargetRotation>(heavyShip, spaceship::TargetRotation{targetRot});

	constexpr float dt = 0.1f;
	moveRequestSystem.update(context, dt);

	const auto &rotLight = context.registry.get<physics::Rotation>(lightShip);
	const auto &rotHeavy = context.registry.get<physics::Rotation>(heavyShip);

	const float turnedLight = angleDifference(QuaternionIdentity(), rotLight.value);
	const float turnedHeavy = angleDifference(QuaternionIdentity(), rotHeavy.value);

	CHECK(turnedLight > turnedHeavy);
	CHECK(turnedLight == Catch::Approx(turnedHeavy * 2.0f).margin(0.1f));
}

