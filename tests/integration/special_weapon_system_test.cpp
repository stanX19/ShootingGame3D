#include "catch2/catch_amalgamated.hpp"
#include "game_context.hpp"
#include "entities.hpp"
#include "events.hpp"
#include "weapons.hpp"
#include "components/weapon.hpp"
#include "components/physics.hpp"
#include "components/combat.hpp"
#include "components/identity.hpp"
#include "components/sound.hpp"
#include "components/warp.hpp"
#include "systems/system_ai_shoot_control.hpp"
#include "systems/system_special_weapon_shoot.hpp"
#include "systems/system_weapon_update_can_fire.hpp"
#include "systems/system_weapon_shoot.hpp"
#include "systems/system_weapon_update_fire_status.hpp"
#include "raymath.h"
#include <algorithm>
#include <stdexcept>
#include <vector>

static void ensureHeadlessWindow() {
	if (!IsWindowReady()) {
		SetConfigFlags(FLAG_WINDOW_HIDDEN);
		InitWindow(64, 64, "headless_test");
	}
}

struct SoundEventCapture {
	std::vector<sound::Id> ids;

	void onSound(const event::SoundEvent &evt) {
		ids.push_back(evt.soundId);
	}
};

TEST_CASE("WeaponRegistry strictly enforces special vs missile mount separation", "[integration][weapon]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.init({{"weapons", "assets/config/weapons.json"}});
	context.weaponRegistry.init(context.config);

	const auto missileIds = context.weaponRegistry.getWeaponIdsByCategory("missile");
	const auto specialIds = context.weaponRegistry.getWeaponIdsByCategory("special");
	REQUIRE_FALSE(missileIds.empty());
	REQUIRE_FALSE(specialIds.empty());

	for (const std::string &id : missileIds) {
		const auto *data = context.weaponRegistry.getWeaponData(id);
		REQUIRE(data != nullptr);
		CHECK_FALSE(data->isSpecial);
		CHECK(context.weaponRegistry.isMountCompatible("missile", id));
		CHECK_FALSE(context.weaponRegistry.isMountCompatible("special", id));
	}

	for (const std::string &id : specialIds) {
		CHECK(context.weaponRegistry.isMountCompatible("special", id));
		CHECK_FALSE(context.weaponRegistry.isMountCompatible("missile", id));
	}

	// Special abilities inherit defaultTemplate (generalWeapon) without projectile fields, and reference decodable audio
	const auto bulletTypeIds = context.weaponRegistry.getWeaponIdsByType("bullet");
	int checkedSpecialAbilities = 0;
	for (const std::string &id : specialIds) {
		const auto *data = context.weaponRegistry.getWeaponData(id);
		REQUIRE(data != nullptr);
		if (!data->resolvedJson.contains("specialType")) {
			continue;
		}
		++checkedSpecialAbilities;
		CHECK(data->type == context.config.getString("weapons.defaultTemplate", ""));
		CHECK(std::find(bulletTypeIds.begin(), bulletTypeIds.end(), id) == bulletTypeIds.end());
		CHECK(data->resolvedJson.contains("cooldown"));
		CHECK_FALSE(data->resolvedJson.contains("baseSpeed"));
		REQUIRE(data->resolvedJson.contains("sound"));
		const std::string soundPath = data->resolvedJson["sound"].get<std::string>();
		const Wave wave = LoadWave(soundPath.c_str());
		CHECK(IsWaveValid(wave));
		UnloadWave(wave);
	}
	REQUIRE(checkedSpecialAbilities > 0);
}

TEST_CASE("emplaceConfiguredWeapon throws on unrecognized specialType", "[integration][special]") {
	ensureHeadlessWindow();
	GameContext context;
	const entt::entity ship = context.registry.create();
	const nlohmann::json invalidDef = {{"specialType", "nonexistentAbility"}};

	CHECK_THROWS_AS(weapon::emplaceConfiguredWeapon(context, ship, invalidDef), std::invalid_argument);
}

TEST_CASE("spawnPlayer uses registry default special weapon when loadout.specialWeapon is empty", "[integration][weapon]") {
	ensureHeadlessWindow();
	GameContext context;
	context.config.init({
		{"units", "assets/config/units.json"},
		{"turrets", "assets/config/turrets.json"},
		{"spaceship", "assets/config/spaceships.json"},
		{"weapons", "assets/config/weapons.json"},
		{"loadout", "assets/config/loadout.json"}
	});
	context.weaponRegistry.init(context.config);
	context.config.setString("loadout.shipId", "basic");
	context.config.setString("loadout.specialWeapon", "");

	const entt::entity player = spawnPlayer(context, Vector3Zeros);
	REQUIRE(context.registry.valid(player));
	CHECK(context.registry.all_of<weapon::tag::IsSpecialWeapon>(player));
	CHECK(context.registry.all_of<weapon::tag::IsWeapon>(player));
}

TEST_CASE("SpecialWeaponShoot executes Short Warp inheriting pre-warp speed and emitting sound for player only", "[integration][special]") {
	ensureHeadlessWindow();
	GameContext context;
	systems::SpecialWeaponShoot system;
	SoundEventCapture capture;
	context.dispatcher.sink<event::SoundEvent>().connect<&SoundEventCapture::onSound>(capture);

	const entt::entity playerShip = context.registry.create();
	context.currentPlayer = playerShip;
	context.registry.emplace<physics::Position>(playerShip, physics::Position{Vector3{0.0f, 0.0f, 10.0f}});
	context.registry.emplace<physics::Rotation>(playerShip, physics::Rotation{QuaternionIdentity()});
	context.registry.emplace<physics::Velocity>(playerShip, physics::Velocity{Vector3{0.0f, 0.0f, 135.0f}});
	context.registry.emplace<sound::ShootSound>(playerShip, sound::RANDOM_LAZER_SHOOT, 0.6f);
	context.registry.emplace<weapon::ShortWarpAbility>(playerShip, weapon::ShortWarpAbility{100.0f, 1000.0f, 0.15f});
	context.registry.emplace<weapon::JustFired>(playerShip, weapon::JustFired{1.0f});

	const entt::entity aiShip = context.registry.create();
	context.registry.emplace<physics::Position>(aiShip, physics::Position{Vector3Zeros});
	context.registry.emplace<physics::Rotation>(aiShip, physics::Rotation{QuaternionIdentity()});
	context.registry.emplace<sound::ShootSound>(aiShip, sound::RANDOM_BULLET_SHOOT, 0.6f);
	context.registry.emplace<weapon::ShortWarpAbility>(aiShip, weapon::ShortWarpAbility{50.0f, 500.0f, 0.1f});
	context.registry.emplace<weapon::JustFired>(aiShip, weapon::JustFired{1.0f});

	system.update(context, 0.016f);
	context.dispatcher.update();

	const auto *warpComp = context.registry.try_get<warp::Warp>(playerShip);
	REQUIRE(warpComp != nullptr);
	CHECK(warpComp->destination.z == Catch::Approx(110.0f));
	CHECK(warpComp->maxSpeed == Catch::Approx(1000.0f));
	CHECK(warpComp->accelTime == Catch::Approx(0.15f));
	CHECK(warpComp->cruiseSpeed == Catch::Approx(135.0f));

	const auto *aiWarp = context.registry.try_get<warp::Warp>(aiShip);
	REQUIRE(aiWarp != nullptr);
	CHECK(aiWarp->cruiseSpeed == Catch::Approx(0.0f));

	REQUIRE(capture.ids.size() == 1);
	CHECK(capture.ids.front() == sound::RANDOM_LAZER_SHOOT);
}

TEST_CASE("SpecialWeaponShoot executes Repair Pulse restoring HP and Shield and emitting sound via Owner", "[integration][special]") {
	ensureHeadlessWindow();
	GameContext context;
	systems::SpecialWeaponShoot system;
	SoundEventCapture capture;
	context.dispatcher.sink<event::SoundEvent>().connect<&SoundEventCapture::onSound>(capture);

	const entt::entity playerRoot = context.registry.create();
	context.currentPlayer = playerRoot;
	const entt::entity ship = context.registry.create();
	context.registry.emplace<identity::Owner>(ship, identity::Owner{playerRoot});

	combat::HP hp{100.0f};
	hp.value = 30.0f;
	context.registry.emplace<combat::HP>(ship, hp);

	combat::EnergyShield shield{100.0f};
	shield.hp = 20.0f;
	context.registry.emplace<combat::EnergyShield>(ship, shield);

	context.registry.emplace<sound::ShootSound>(ship, sound::RANDOM_LAZER_SHOOT, 0.5f);
	context.registry.emplace<weapon::RepairPulseAbility>(ship, weapon::RepairPulseAbility{40.0f, 50.0f});
	context.registry.emplace<weapon::JustFired>(ship, weapon::JustFired{1.0f});

	system.update(context, 0.016f);
	context.dispatcher.update();

	const auto [hpPtr, shieldPtr] = context.registry.try_get<const combat::HP, const combat::EnergyShield>(ship);
	REQUIRE(hpPtr != nullptr);
	REQUIRE(shieldPtr != nullptr);
	CHECK(hpPtr->value == Catch::Approx(70.0f));
	CHECK(shieldPtr->hp == Catch::Approx(70.0f));
	REQUIRE(capture.ids.size() == 1);
	CHECK(capture.ids.front() == sound::RANDOM_LAZER_SHOOT);
}

TEST_CASE("AiShootControl allows FireRequest during WarpStaging and suppresses it during Warp while WeaponShoot resets charge", "[integration][special]") {
	ensureHeadlessWindow();
	GameContext context;
	systems::AiShootControl aiShootControl;
	systems::WeaponShoot weaponShoot;

	const entt::entity target = context.registry.create();
	context.registry.emplace<physics::Position>(target, physics::Position{Vector3{0.0f, 0.0f, 100.0f}});

	const entt::entity ship = context.registry.create();
	context.registry.emplace<physics::Position>(ship, physics::Position{Vector3Zeros});
	context.registry.emplace<weapon::AimDirection>(ship, weapon::AimDirection{Vector3{0.0f, 0.0f, 1.0f}});
	context.registry.emplace<weapon::AimTarget>(ship, weapon::AimTarget{target});
	context.registry.emplace<weapon::tag::IsWeapon>(ship);
	context.registry.emplace<weapon::tag::AIControlledFire>(ship);

	const entt::entity turret = context.registry.create();
	context.registry.emplace<physics::Position>(turret, physics::Position{Vector3Zeros});
	context.registry.emplace<weapon::AimDirection>(turret, weapon::AimDirection{Vector3{0.0f, 0.0f, 1.0f}});
	context.registry.emplace<weapon::AimTarget>(turret, weapon::AimTarget{target});
	context.registry.emplace<weapon::tag::IsWeapon>(turret);
	context.registry.emplace<weapon::tag::AIControlledFire>(turret);
	context.registry.emplace<weapon::WeaponParent>(turret, weapon::WeaponParent{ship});
	const entt::entity dummyTemplate = context.templateReg.create();
	context.registry.emplace<weapon::Weapon>(turret, weapon::Weapon{dummyTemplate});
	weapon::ChargedWeapon charged{1.5f};
	charged.currentCharge = 1.2f;
	context.registry.emplace<weapon::ChargedWeapon>(turret, charged);

	const entt::entity ownedWeapon = context.registry.create();
	context.registry.emplace<physics::Position>(ownedWeapon, physics::Position{Vector3Zeros});
	context.registry.emplace<weapon::AimDirection>(ownedWeapon, weapon::AimDirection{Vector3{0.0f, 0.0f, 1.0f}});
	context.registry.emplace<weapon::AimTarget>(ownedWeapon, weapon::AimTarget{target});
	context.registry.emplace<weapon::tag::IsWeapon>(ownedWeapon);
	context.registry.emplace<weapon::tag::AIControlledFire>(ownedWeapon);
	context.registry.emplace<identity::Owner>(ownedWeapon, identity::Owner{ship});

	// Normal flight: aligned AI weapons emit FireRequest
	aiShootControl.update(context, 0.016f);
	CHECK(context.registry.all_of<weapon::tag::FireRequest>(ship));
	CHECK(context.registry.all_of<weapon::tag::FireRequest>(turret));
	CHECK(context.registry.all_of<weapon::tag::FireRequest>(ownedWeapon));

	// During WarpStaging: firing remains allowed
	context.registry.emplace<warp::WarpStaging>(ship);
	aiShootControl.update(context, 0.016f);
	CHECK(context.registry.all_of<weapon::tag::FireRequest>(ship));
	CHECK(context.registry.all_of<weapon::tag::FireRequest>(turret));
	CHECK(context.registry.all_of<weapon::tag::FireRequest>(ownedWeapon));

	// During Warp: FireRequest suppressed at source; WeaponShoot resets charge naturally
	context.registry.remove<warp::WarpStaging>(ship);
	context.registry.emplace<warp::Warp>(ship);
	aiShootControl.update(context, 0.016f);
	CHECK_FALSE(context.registry.all_of<weapon::tag::FireRequest>(ship));
	CHECK_FALSE(context.registry.all_of<weapon::tag::FireRequest>(turret));
	CHECK_FALSE(context.registry.all_of<weapon::tag::FireRequest>(ownedWeapon));
	weaponShoot.update(context, 0.016f);
	CHECK(context.registry.get<weapon::ChargedWeapon>(turret).currentCharge == Catch::Approx(0.0f));

	// After Warp completes: FireRequest resumes
	context.registry.remove<warp::Warp>(ship);
	aiShootControl.update(context, 0.016f);
	CHECK(context.registry.all_of<weapon::tag::FireRequest>(ship));
	CHECK(context.registry.all_of<weapon::tag::FireRequest>(turret));
	CHECK(context.registry.all_of<weapon::tag::FireRequest>(ownedWeapon));
}

TEST_CASE("WeaponUpdateFireStatus clears IsFiring and JustFired for SpecialWeapon entities", "[integration][special]") {
	ensureHeadlessWindow();
	GameContext context;
	systems::WeaponUpdateCanFire canFireSystem;
	systems::WeaponShoot weaponShoot;
	systems::SpecialWeaponShoot specialShoot;
	systems::WeaponUpdateFireStatus fireStatus;

	const entt::entity ship = context.registry.create();
	context.registry.emplace<physics::Position>(ship, physics::Position{Vector3Zeros});
	context.registry.emplace<physics::Rotation>(ship, physics::Rotation{QuaternionIdentity()});
	context.registry.emplace<weapon::tag::IsWeapon>(ship);
	context.registry.emplace<weapon::ShortWarpAbility>(ship, weapon::ShortWarpAbility{50.0f, 500.0f, 0.1f});
	context.registry.emplace<weapon::tag::FireRequest>(ship);

	canFireSystem.update(context, 0.016f);
	weaponShoot.update(context, 0.016f);
	specialShoot.update(context, 0.016f);
	fireStatus.update(context, 0.016f);

	CHECK(context.registry.all_of<warp::Warp>(ship));
	CHECK_FALSE(context.registry.all_of<weapon::tag::IsFiring>(ship));
	CHECK_FALSE(context.registry.all_of<weapon::JustFired>(ship));
}
