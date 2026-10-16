#include "weapons.hpp"
#include "utils.hpp"
#include "utils/color_utils.hpp"
#include "components/sound.hpp"
#include "components/effect.hpp"
#include "components/collision.hpp"
#include "game_config.hpp"
#include <algorithm>



namespace
{
	const Color BASE_COLOR = GRAY;
	const Color NUKE_EXPLOSION_COLOR = {0, 255, 255, 255};
	constexpr float DEFAULT_MASS = 5.0f;

	void emplaceMissileWeaponCommon(GameContext &context, entt::entity entity, sound::Id shootSoundId = sound::RANDOM_MISSILE_SHOOT)
	{
		context.registry.emplace_or_replace<weapon::tag::IsWeapon>(entity);
		context.registry.emplace_or_replace<weapon::AimTarget>(entity);
		context.registry.emplace_or_replace<weapon::AimDirection>(entity);
		context.registry.emplace_or_replace<sound::ShootSound>(entity, shootSoundId, 0.5f);
	}

	float getDefaultInstantDamage(const GameConfig &globalCfg, const GameConfig &cfg, float legacyMultiplier)
	{
		const float baseDamage = globalCfg.getFloat(
			"weapons.missile.instantDamage",
			globalCfg.getFloat("weapons.missile.baseDamage", 250.0f)
		);
		return cfg.getFloat(
			"instantDamage",
			baseDamage * cfg.getFloat("damageMultiplier", legacyMultiplier)
		);
	}

	void emplaceMissileDeathEffects(
		GameContext &context,
		entt::entity bulletTemplate,
		const GameConfig &cfg,
		float radius,
		float defaultInstantDamage,
		Color explosionColor = effect::EXPLOSION_COLOR
	)
	{
		const float defaultExplosionStartRadius = radius * 0.5f;
		// Keep pulse damage and visual growth independent. Rule of thumb: a missile with
		// a large instant AOE should usually start its visible explosion near that radius;
		// small missiles can start smaller to preserve gradual visual expansion.
		const float instantRadius = std::max(0.0f, cfg.getFloat("instantRadius", defaultExplosionStartRadius));
		const float explosionStartRadius = std::max(
			0.0f,
			cfg.getFloat("explosionStartRadius", defaultExplosionStartRadius)
		);

		context.templateReg.emplace<effect::InstantDamageOnDeath>(
			bulletTemplate,
			effect::InstantDamageOnDeath{
				defaultInstantDamage,
				instantRadius
			}
		);
		context.templateReg.emplace<effect::ExplodeOnDeath>(
			bulletTemplate,
			effect::ExplodeOnDeath{
				cfg.getFloat("explosionFinalRadius", radius * 10.0f),
				explosionStartRadius,
				cfg.getFloat("explosionDuration", effect::DEFAULT_EXPLOSION_DURATION),
				cfg.getFloat("explosionDamage", effect::DEFAULT_EXPLOSION_DAMAGE),
				explosionColor
			}
		);
	}

	entt::entity createMissileTemplate(GameContext &context, const GameConfig &weaponCfg, float rad, float mass)
	{
		const auto &cfg = context.config;
		const float arenaSize = cfg.getFloat("game.arenaSize", 2000.0f);
		const float lifespan = cfg.getFloat("weapons.missile.lifespan", 20.0f);
		const float bodyDamage = cfg.getFloat("weapons.missile.bodyDamage", 2.5f);
		const Vector3 missileBound = {arenaSize * 2, arenaSize * 2, arenaSize * 2};

		entt::entity missile = context.templateReg.create();
		const t_model_id model = context.modelManager.loadModel("assets/Models/missile/missile.glb");
		const Color color = color_utils::getWeaponColor(weaponCfg, cfg, "missile", "color", BASE_COLOR);
		const Color trailColor = color_utils::getWeaponColor(weaponCfg, cfg, "missile", "trailColor", ORANGE);

		context.templateReg.emplace<render::tag::VelocitySyncModelRot>(missile);
		context.templateReg.emplace<collision::CollisionBody>(missile, collision::CollisionBody{rad});
		context.templateReg.emplace<combat::Damage>(missile, combat::Damage{bodyDamage});
		context.templateReg.emplace<render::RenderBody>(missile, render::RenderBody{model, color, rad});
		context.templateReg.emplace<lifetime::DisappearBound>(missile, missileBound * -1, missileBound);
		context.templateReg.emplace<effect::HasSimpleTrail>(
			missile,
			rad * 0.8f,
			trailColor,
			0.30f,
			8,
			1.0f
		);
		context.templateReg.emplace<physics::Rotation>(missile);
		context.templateReg.emplace<physics::tag::VelocitySyncRot>(missile);
		context.templateReg.emplace<spaceship::MoveTarget>(missile);
		context.templateReg.emplace<spaceship::tag::AIMoveControl>(missile);
		context.templateReg.emplace<spaceship::tag::Suicidal>(missile);
		context.templateReg.emplace<weapon::tag::Missile>(missile);
		context.templateReg.emplace<lifetime::Lifespan>(missile, lifetime::Lifespan{lifespan});
		context.templateReg.emplace<sound::DeathSound>(missile, sound::RANDOM_EXPLOSION, std::min(1.0f, rad / 1.0f * 0.5f));
		context.templateReg.emplace<physics::Mass>(missile, mass);
		context.templateReg.emplace<collision::tag::SingleCollisionPerFrame>(missile);
		return missile;
	}

	float getBaseSpread(const GameConfig &cfg)
	{
		const float combatDist = cfg.getFloat("game.combatDist", 1000.0f);
		const float rangeMultiplier = cfg.getFloat("weapons.missile.effectiveRangeMultiplier", 5.0f);
		const float effectiveRange = combatDist * rangeMultiplier;
		return std::atan2(1.0f, effectiveRange);
	}
}

void weapon::emplaceGenericMissile(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;

	float baseSpeed = globalCfg.getFloat("weapons.missile.baseSpeed", 100.0f);
	float baseSpread = getBaseSpread(globalCfg);

	float radius = cfg.getFloat("radius", 0.5f);
	float hp = cfg.getFloat("hp", 1.0f);
	float instantDamage = getDefaultInstantDamage(globalCfg, cfg, 1.0f);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 1.0f);
	float turnSpeed = cfg.getFloat("turnSpeed", 0.5f);
	int bulletCount = cfg.getInt("bulletCount", 1);
	float cooldown = cfg.getFloat("cooldown", 1.0f);
	float mass = cfg.getFloat("mass", DEFAULT_MASS);

	entt::entity bulletTemplate = createMissileTemplate(context, cfg, radius, mass);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	emplaceMissileDeathEffects(context, bulletTemplate, cfg, radius, instantDamage);
	context.templateReg.emplace<spaceship::TurnSpeed>(bulletTemplate, spaceship::TurnSpeed{turnSpeed});

	if (float acceleration = cfg.getFloat("acceleration", 0.0f); acceleration > 0.0f)
		context.templateReg.emplace<physics::ScalarAcceleration>(bulletTemplate, physics::ScalarAcceleration{acceleration});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(baseSpread);
	weapon.bulletData.bulletCount = bulletCount;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceMissileWeaponCommon(context, entity, cfg.getString("sound", "").empty() ? sound::RANDOM_MISSILE_SHOOT : context.soundManager.loadSound(cfg.getString("sound", "")));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});

	if (int ammo = cfg.getInt("ammo", 0); ammo > 0)
	{
		context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{static_cast<float>(ammo), static_cast<float>(ammo)});
		if (float ammoRegen = cfg.getFloat("ammoRegen", 0.0f); ammoRegen > 0.0f)
			context.registry.emplace_or_replace<weapon::AmmoRegen>(entity, weapon::AmmoRegen{ammoRegen});
		if (float ammoReload = cfg.getFloat("reloadTime", cfg.getFloat("ammoReload", 0.0f)); ammoReload > 0.0f)
			context.registry.emplace_or_replace<weapon::AmmoReload>(entity, weapon::AmmoReload{ammoReload});
	}

	if (float extendFireRequest = cfg.getFloat("extendFireRequest", 0.0f); extendFireRequest > 0.0f)
		context.registry.emplace_or_replace<weapon::ExtendFireRequest>(entity, weapon::ExtendFireRequest{extendFireRequest});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Generic Missile"));
}

void weapon::emplaceWeaponMissileBasic(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;
	const std::string path = "weapons.missile.basic.";

	float baseSpeed = globalCfg.getFloat("weapons.missile.baseSpeed", 100.0f);
	float baseSpread = getBaseSpread(globalCfg);

	float radius = cfg.getFloat("radius", 0.5f);
	float hp = cfg.getFloat("hp", 1.0f);
	float instantDamage = getDefaultInstantDamage(globalCfg, cfg, 1.0f);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 1.0f);
	float acceleration = cfg.getFloat("acceleration", 100.0f);
	float turnSpeed = cfg.getFloat("turnSpeed", 0.5f);
	int ammo = cfg.getInt("ammo", 2);
	float ammoRegen = cfg.getFloat("ammoRegen", 0.0667f);
	float cooldown = cfg.getFloat("cooldown", 1.0f);
	float mass = cfg.getFloat("mass", DEFAULT_MASS);

	entt::entity bulletTemplate = createMissileTemplate(context, cfg, radius, mass);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	emplaceMissileDeathEffects(context, bulletTemplate, cfg, radius, instantDamage);
	context.templateReg.emplace<physics::ScalarAcceleration>(bulletTemplate, physics::ScalarAcceleration{acceleration});
	context.templateReg.emplace<spaceship::TurnSpeed>(bulletTemplate, spaceship::TurnSpeed{turnSpeed});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(baseSpread);
	weapon.bulletData.bulletCount = 1;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceMissileWeaponCommon(context, entity, cfg.getString("sound", "").empty() ? sound::RANDOM_MISSILE_SHOOT : context.soundManager.loadSound(cfg.getString("sound", "")));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{static_cast<float>(ammo), static_cast<float>(ammo)});
	context.registry.emplace_or_replace<weapon::AmmoRegen>(entity, weapon::AmmoRegen{ammoRegen});
	context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Missile Basic"));
}

void weapon::emplaceWeaponMissileSwarm(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;
	const std::string path = "weapons.missile.swarm.";

	float baseSpeed = globalCfg.getFloat("weapons.missile.baseSpeed", 100.0f);
	float baseLifespan = globalCfg.getFloat("weapons.missile.lifespan", 20.0f);

	float radius = cfg.getFloat("radius", 0.15f);
	float hp = cfg.getFloat("hp", 1.0f);
	float turnSpeed = cfg.getFloat("turnSpeed", 0.75f);
	float lifespanMultiplier = cfg.getFloat("lifespanMultiplier", 0.5f);
	float spreadAngle = cfg.getFloat("spreadAngle", 0.785f);
	int bulletCount = cfg.getInt("bulletCount", 4);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 2.0f);
	int ammo = cfg.getInt("ammo", 3);
	float reloadTime = cfg.getFloat("reloadTime", 15.0f);
	float cooldown = cfg.getFloat("cooldown", 0.25f);
	float extendFireRequest = cfg.getFloat("extendFireRequest", 2.0f);
	float mass = cfg.getFloat("mass", DEFAULT_MASS);

	entt::entity bulletTemplate = createMissileTemplate(context, cfg, radius, mass);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	emplaceMissileDeathEffects(
		context,
		bulletTemplate,
		cfg,
		radius,
		getDefaultInstantDamage(globalCfg, cfg, 0.0f)
	);
	context.templateReg.emplace<spaceship::TurnSpeed>(bulletTemplate, spaceship::TurnSpeed{turnSpeed});
	context.templateReg.emplace_or_replace<lifetime::Lifespan>(bulletTemplate, lifetime::Lifespan{baseLifespan * lifespanMultiplier});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(spreadAngle);
	weapon.bulletData.bulletCount = bulletCount;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceMissileWeaponCommon(context, entity, cfg.getString("sound", "").empty() ? sound::RANDOM_MISSILE_SHOOT : context.soundManager.loadSound(cfg.getString("sound", "")));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{static_cast<float>(ammo), static_cast<float>(ammo)});
	context.registry.emplace_or_replace<weapon::AmmoReload>(entity, weapon::AmmoReload{reloadTime});
	context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});
	context.registry.emplace_or_replace<weapon::ExtendFireRequest>(entity, weapon::ExtendFireRequest{extendFireRequest});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Missile Swarm"));
}

void weapon::emplaceWeaponMissileTorpedo(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;
	const std::string path = "weapons.missile.torpedo.";

	float baseSpeed = globalCfg.getFloat("weapons.missile.baseSpeed", 100.0f);
	float baseSpread = getBaseSpread(globalCfg);

	float radius = cfg.getFloat("radius", 0.25f);
	float hp = cfg.getFloat("hp", 1.0f);
	float instantDamage = getDefaultInstantDamage(globalCfg, cfg, 0.25f);
	float turnSpeed = cfg.getFloat("turnSpeed", 0.1f);
	int ammo = cfg.getInt("ammo", 4);
	float reloadTime = cfg.getFloat("reloadTime", 20.0f);
	float cooldown = cfg.getFloat("cooldown", 0.2f);
	float extendFireRequest = cfg.getFloat("extendFireRequest", 2.0f);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 2.0f);
	float mass = cfg.getFloat("mass", DEFAULT_MASS);

	entt::entity bulletTemplate = createMissileTemplate(context, cfg, radius, mass);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	emplaceMissileDeathEffects(context, bulletTemplate, cfg, radius, instantDamage);
	context.templateReg.emplace<spaceship::TurnSpeed>(bulletTemplate, spaceship::TurnSpeed{turnSpeed});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(baseSpread);
	weapon.bulletData.bulletCount = 1;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceMissileWeaponCommon(context, entity, cfg.getString("sound", "").empty() ? sound::RANDOM_MISSILE_SHOOT : context.soundManager.loadSound(cfg.getString("sound", "")));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{static_cast<float>(ammo), static_cast<float>(ammo)});
	context.registry.emplace_or_replace<weapon::AmmoReload>(entity, weapon::AmmoReload{reloadTime});
	context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});
	context.registry.emplace_or_replace<weapon::ExtendFireRequest>(entity, weapon::ExtendFireRequest{extendFireRequest});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Torpedo"));
}

void weapon::emplaceWeaponMissileNuke(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;
	const std::string path = "weapons.missile.nuke.";

	float baseSpeed = globalCfg.getFloat("weapons.missile.baseSpeed", 100.0f);
	float baseSpread = getBaseSpread(globalCfg);

	float radius = cfg.getFloat("radius", 2.0f);
	float hp = cfg.getFloat("hp", 250.0f);
	float instantDamage = getDefaultInstantDamage(globalCfg, cfg, 10.0f);
	float turnSpeed = cfg.getFloat("turnSpeed", 1.5f);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 0.5f);
	float delayedDamageTime = cfg.getFloat("delayedDamageTime", 40.0f);
	float delayedDamage = cfg.getFloat("delayedDamage", 1000000.0f);
	int ammo = cfg.getInt("ammo", 1);
	float reloadTime = cfg.getFloat("reloadTime", 30.0f);
	float mass = cfg.getFloat("mass", DEFAULT_MASS);

	entt::entity bulletTemplate = createMissileTemplate(context, cfg, radius, mass);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	emplaceMissileDeathEffects(context, bulletTemplate, cfg, radius, instantDamage, NUKE_EXPLOSION_COLOR);
	context.templateReg.emplace<spaceship::TurnSpeed>(bulletTemplate, spaceship::TurnSpeed{turnSpeed});
	context.templateReg.remove<lifetime::Lifespan>(bulletTemplate);
	context.templateReg.emplace<combat::DelayedDamage>(bulletTemplate, combat::DelayedDamage{delayedDamageTime, delayedDamage});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(baseSpread);
	weapon.bulletData.bulletCount = 1;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceMissileWeaponCommon(context, entity, cfg.getString("sound", "").empty() ? sound::RANDOM_MISSILE_SHOOT : context.soundManager.loadSound(cfg.getString("sound", "")));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{static_cast<float>(ammo), static_cast<float>(ammo)});
	context.registry.emplace_or_replace<weapon::AmmoReload>(entity, weapon::AmmoReload{reloadTime});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Nuke"));
}

void weapon::emplaceWeaponMissileSniper(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;
	const std::string path = "weapons.missile.sniper.";

	float baseSpeed = globalCfg.getFloat("weapons.missile.baseSpeed", 100.0f);

	float radius = cfg.getFloat("radius", 0.5f);
	float hp = cfg.getFloat("hp", 1.0f);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 10.0f);
	float cooldown = cfg.getFloat("cooldown", 2.0f);
	float spreadAngle = cfg.getFloat("spreadAngle", 0.0f);
	float mass = cfg.getFloat("mass", DEFAULT_MASS);

	entt::entity bulletTemplate = createMissileTemplate(context, cfg, radius, mass);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	emplaceMissileDeathEffects(
		context,
		bulletTemplate,
		cfg,
		radius,
		getDefaultInstantDamage(globalCfg, cfg, 0.0f)
	);

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(spreadAngle);
	weapon.bulletData.bulletCount = 1;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceMissileWeaponCommon(context, entity, cfg.getString("sound", "").empty() ? sound::RANDOM_MISSILE_SHOOT : context.soundManager.loadSound(cfg.getString("sound", "")));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Missile Sniper"));
}

void weapon::emplaceWeaponMissileFlares(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;
	const std::string path = "weapons.missile.flares.";

	float baseSpeed = globalCfg.getFloat("weapons.missile.baseSpeed", 100.0f);
	float baseLifespan = globalCfg.getFloat("weapons.missile.lifespan", 20.0f);

	float radius = cfg.getFloat("radius", 0.15f);
	float hp = cfg.getFloat("hp", 1.0f);
	float turnSpeed = cfg.getFloat("turnSpeed", 0.05f);
	float lifespanMultiplier = cfg.getFloat("lifespanMultiplier", 0.2f);
	float spreadAngle = cfg.getFloat("spreadAngle", 1.571f);
	int bulletCount = cfg.getInt("bulletCount", 2);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 0.5f);
	int ammo = cfg.getInt("ammo", 4);
	float ammoReload = cfg.getFloat("ammoReload", 8.0f);
	float cooldown = cfg.getFloat("cooldown", 0.2f);
	float extendFireRequest = cfg.getFloat("extendFireRequest", 1.0f);
	float mass = cfg.getFloat("mass", DEFAULT_MASS);

	entt::entity bulletTemplate = createMissileTemplate(context, cfg, radius, mass);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	context.templateReg.emplace<combat::tag::Targetable>(bulletTemplate);
	context.templateReg.emplace<spaceship::TurnSpeed>(bulletTemplate, spaceship::TurnSpeed{turnSpeed});
	context.templateReg.emplace_or_replace<lifetime::Lifespan>(bulletTemplate, lifetime::Lifespan{baseLifespan * lifespanMultiplier});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(spreadAngle);
	weapon.bulletData.bulletCount = bulletCount;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceMissileWeaponCommon(context, entity, cfg.getString("sound", "").empty() ? sound::RANDOM_MISSILE_SHOOT : context.soundManager.loadSound(cfg.getString("sound", "")));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{static_cast<float>(ammo), static_cast<float>(ammo)});
	context.registry.emplace_or_replace<weapon::AmmoReload>(entity, weapon::AmmoReload{ammoReload});
	context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});
	context.registry.emplace_or_replace<weapon::ExtendFireRequest>(entity, weapon::ExtendFireRequest{extendFireRequest});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Flares"));
}
