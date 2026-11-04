#include "catch2/catch_amalgamated.hpp"
#include "game_context.hpp"
#include "components/faction.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/combat.hpp"
#include "components/weapon.hpp"
#include "components/lifetime.hpp"
#include "weapons.hpp"
#include "systems.hpp"

namespace {
void ensureHeadlessWindow() {
	if (!IsWindowReady()) {
		SetConfigFlags(FLAG_WINDOW_HIDDEN);
		InitWindow(64, 64, "headless_test");
	}
}
} // namespace

TEST_CASE("BVR: Friendly radar in Sector Alpha enables BVR lock for rear ship at Blue Base", "[integration][bvr]") {
	GameContext context;
	context.config.COMBAT_DIST = 1750;

	// Rear ship at Blue Base (z = -7500), looking towards +Z
	const entt::entity rearShip = context.registry.create();
	context.registry.emplace<faction::Faction>(rearShip, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(rearShip, Vector3{0.0f, 0.0f, -7500.0f});
	context.registry.emplace<physics::Rotation>(rearShip, QuaternionIdentity());
	context.registry.emplace<weapon::AimTarget>(rearShip);
	context.registry.emplace<weapon::tag::IsWeapon>(rearShip);
	context.registry.emplace<weapon::tag::AIControlledAim>(rearShip);
	context.registry.emplace<combat::Radar>(rearShip, combat::Radar{1750.0f});

	// Forward ally in Sector Alpha (z = 0)
	const entt::entity forwardAlly = context.registry.create();
	context.registry.emplace<faction::Faction>(forwardAlly, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(forwardAlly, Vector3{0.0f, 0.0f, 0.0f});
	context.registry.emplace<combat::Radar>(forwardAlly, combat::Radar{1750.0f});

	// Red enemy in Sector Alpha (z = 500, distance to forwardAlly is 500m < 1750m)
	const entt::entity enemy = context.registry.create();
	context.registry.emplace<faction::Faction>(enemy, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemy, Vector3{0.0f, 0.0f, 500.0f});
	context.registry.emplace<combat::tag::Targetable>(enemy);

	systems::AiFindTarget sysAiFindTarget;
	sysAiFindTarget.update(context, 0.016f);

	const auto *aim = context.registry.try_get<weapon::AimTarget>(rearShip);
	REQUIRE(aim != nullptr);
	CHECK(aim->entity == enemy);
}

TEST_CASE("BVR: Without forward radar, rear ship cannot lock on BVR enemy", "[integration][bvr]") {
	GameContext context;
	context.config.COMBAT_DIST = 1750;

	// Rear ship at Blue Base (z = -7500), looking towards +Z
	const entt::entity rearShip = context.registry.create();
	context.registry.emplace<faction::Faction>(rearShip, faction::Faction{faction::FAC_BLUE});
	context.registry.emplace<physics::Position>(rearShip, Vector3{0.0f, 0.0f, -7500.0f});
	context.registry.emplace<physics::Rotation>(rearShip, QuaternionIdentity());
	context.registry.emplace<weapon::AimTarget>(rearShip);
	context.registry.emplace<weapon::tag::IsWeapon>(rearShip);
	context.registry.emplace<weapon::tag::AIControlledAim>(rearShip);
	context.registry.emplace<combat::Radar>(rearShip, combat::Radar{1750.0f});

	// Enemy in Sector Alpha (z = 500), distance to rearShip is 8000m > 1750m
	const entt::entity enemy = context.registry.create();
	context.registry.emplace<faction::Faction>(enemy, faction::Faction{faction::FAC_RED});
	context.registry.emplace<physics::Position>(enemy, Vector3{0.0f, 0.0f, 500.0f});
	context.registry.emplace<combat::tag::Targetable>(enemy);

	// No friendly forward radar in Sector Alpha
	systems::AiFindTarget sysAiFindTarget;
	sysAiFindTarget.update(context, 0.016f);

	const auto *aim = context.registry.try_get<weapon::AimTarget>(rearShip);
	REQUIRE(aim != nullptr);
	CHECK(aim->entity == entt::entity{entt::null});
}

TEST_CASE("BVR: Projectile templates do not have DisappearBound and possess Lifespan", "[integration][bvr]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.COMBAT_DIST = 1750;

	const entt::entity ship = context.registry.create();
	context.registry.emplace<physics::Position>(ship, Vector3{0.0f, 0.0f, 0.0f});
	weapon::emplaceWeaponBasic(context, ship, context.config);

	const auto *wComp = context.registry.try_get<weapon::Weapon>(ship);
	REQUIRE(wComp != nullptr);
	const entt::entity bulletTpl = wComp->bulletTemplate;

	CHECK(!context.templateReg.all_of<lifetime::DisappearBound>(bulletTpl));
	CHECK(context.templateReg.all_of<lifetime::Lifespan>(bulletTpl));
}

TEST_CASE("BVR: Missile launched with locked AimTarget inherits MoveTarget", "[integration][bvr]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.COMBAT_DIST = 1750;
	weapon::utils::assureBulletTypes(context.registry);

	const entt::entity enemy = context.registry.create();
	context.registry.emplace<physics::Position>(enemy, Vector3{0.0f, 0.0f, 5000.0f});

	const entt::entity ship = context.registry.create();
	context.registry.emplace<physics::Position>(ship, Vector3{0.0f, 0.0f, 0.0f});

	weapon::emplaceWeaponMissileBasic(context, ship, context.config);
	context.registry.emplace_or_replace<weapon::AimTarget>(ship, weapon::AimTarget{enemy});
	context.registry.emplace<weapon::tag::CanFire>(ship);
	context.registry.emplace<weapon::tag::FireRequest>(ship);

	systems::WeaponShoot sysShoot;
	sysShoot.update(context, 0.016f);

	auto missileView = context.registry.view<weapon::tag::Missile, spaceship::MoveTarget>();
	REQUIRE(missileView.begin() != missileView.end());
	for (auto missileEntity : missileView) {
		const auto &target = missileView.get<spaceship::MoveTarget>(missileEntity);
		CHECK(target.entity == enemy);
	}
}

TEST_CASE("BVR: Lazer template possesses Lifespan and no DisappearBound", "[integration][bvr]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.COMBAT_DIST = 1750;

	const entt::entity ship = context.registry.create();
	context.registry.emplace<physics::Position>(ship, Vector3{0.0f, 0.0f, 0.0f});
	weapon::emplaceWeaponLazerBasic(context, ship, context.config);

	const auto *wComp = context.registry.try_get<weapon::Weapon>(ship);
	REQUIRE(wComp != nullptr);
	const entt::entity lazerTpl = wComp->bulletTemplate;

	CHECK(!context.templateReg.all_of<lifetime::DisappearBound>(lazerTpl));
	CHECK(context.templateReg.all_of<lifetime::Lifespan>(lazerTpl));
}
