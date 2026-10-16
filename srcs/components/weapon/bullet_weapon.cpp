#include "weapons.hpp"
#include "utils.hpp"
#include "utils/color_utils.hpp"
#include "components/faction.hpp"
#include "components/sound.hpp"
#include "components/identity.hpp"
#include "components/collision.hpp"
#include "game_config.hpp"
#include <string>



namespace
{
	Color getWeaponRenderColor(const GameConfig &cfg, const GameConfig &globalCfg, const std::string &category, Color defaultColor = WHITE)
	{
		return color_utils::getWeaponColor(cfg, globalCfg, category, "color", defaultColor);
	}

	void emplaceBulletWeaponCommon(GameContext &context, entt::entity entity, sound::Id shootSoundId = sound::RANDOM_BULLET_SHOOT)
	{
		context.registry.emplace_or_replace<weapon::tag::IsWeapon>(entity);
		context.registry.emplace_or_replace<weapon::AimTarget>(entity);
		context.registry.emplace_or_replace<weapon::AimDirection>(entity);
		context.registry.emplace_or_replace<sound::ShootSound>(entity, shootSoundId, 0.5f);
	}

	constexpr float DEFAULT_MASS = 0.0f;
	
	entt::entity createBulletTemplate(GameContext &context, const GameConfig &weaponCfg)
	{
		const auto &cfg = context.config;
		const Vector3 bulletBound = {cfg.ARENA_SIZE + cfg.COMBAT_DIST * 2, cfg.ARENA_SIZE + cfg.COMBAT_DIST * 2, cfg.ARENA_SIZE + cfg.COMBAT_DIST * 2};

		entt::entity bullet = context.templateReg.create();
		context.templateReg.emplace<weapon::tag::Bullet>(bullet);
		context.templateReg.emplace<faction::Faction>(bullet, faction::FAC_BULLET);
		context.templateReg.emplace<render::tag::VelocitySyncModelRot>(bullet);
		context.templateReg.emplace<weapon::tag::Kinetic>(bullet);
		context.templateReg.emplace<render::ModelStrech>(bullet, 1.0f);
		context.templateReg.emplace<lifetime::DisappearBound>(bullet, bulletBound * -1, bulletBound);
		context.templateReg.emplace<sound::HitSound>(bullet, sound::RANDOM_BULLET_HIT, 0.4f);
		context.templateReg.emplace<collision::tag::SingleCollisionPerFrame>(bullet);

		const Color trailColor = color_utils::getWeaponColor(weaponCfg, cfg, "bullet", "trailColor", GRAY);
		context.templateReg.emplace<effect::HasSimpleTrail>(bullet, 0.15f, trailColor, 0.05f, 2, 0.5f);
		return bullet;
	}

	float getBaseSpread(const GameConfig &cfg)
	{
		const float rangeMultiplier = cfg.getFloat("weapons.bullet.effectiveRangeMultiplier", 2.0f);
		const float effectiveRange = cfg.COMBAT_DIST * rangeMultiplier;
		return std::atan2(1.0f, effectiveRange);
	}

	t_model_id getBulletModel(GameContext &context)
	{
		std::string path = context.config.getString("weapons.bullet.modelPath", "");
		if (!path.empty())
			return context.modelManager.loadModel(path);
		return context.modelManager.createSphere(8, 8);
	}
}

void weapon::emplaceGenericBullet(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;

	float baseSpeed = globalCfg.getFloat("weapons.bullet.baseSpeed", 800.0f);
	float baseDamage = globalCfg.getFloat("weapons.bullet.baseDamage", 25.0f);
	float baseSpread = getBaseSpread(globalCfg);

	float radius = cfg.getFloat("radius", 0.05f);
	float hp = cfg.getFloat("hp", 1.0f);
	float damageMultiplier = cfg.getFloat("damageMultiplier", 1.0f);
	float spreadMultiplier = cfg.getFloat("spreadMultiplier", 1.0f);
	int bulletCount = cfg.getInt("bulletCount", 1);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 1.0f);
	float lifespan = cfg.getFloat("lifespan", 10.0f);

	t_model_id model = getBulletModel(context);

	entt::entity bulletTemplate = createBulletTemplate(context, cfg);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	context.templateReg.emplace<combat::Damage>(bulletTemplate, combat::Damage{baseDamage * damageMultiplier});
	context.templateReg.emplace<physics::Mass>(bulletTemplate, cfg.getFloat("mass", DEFAULT_MASS));
	context.templateReg.emplace<collision::CollisionBody>(bulletTemplate, collision::CollisionBody{radius});
	context.templateReg.emplace<render::RenderBody>(bulletTemplate, render::RenderBody{model, getWeaponRenderColor(cfg, context.config, "bullet", WHITE), radius});
	context.templateReg.emplace<lifetime::Lifespan>(bulletTemplate, lifetime::Lifespan{lifespan});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(baseSpread * spreadMultiplier);
	weapon.bulletData.bulletCount = bulletCount;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceBulletWeaponCommon(context, entity, context.soundManager.loadSound(cfg, "sound", sound::RANDOM_BULLET_SHOOT));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);

	if (float cooldown = cfg.getFloat("cooldown", -1.0f); cooldown > 0)
		context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});

	if (int ammo = cfg.getInt("ammo", -1); ammo > 0)
		context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{static_cast<float>(ammo), static_cast<float>(ammo)});

	if (float reloadTime = cfg.getFloat("reloadTime", -1.0f); reloadTime > 0)
		context.registry.emplace_or_replace<weapon::AmmoReload>(entity, weapon::AmmoReload{reloadTime});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Generic Bullet"));
}

void weapon::emplaceWeaponMachineGun(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;

	float baseSpeed = globalCfg.getFloat("weapons.bullet.baseSpeed", 800.0f);
	float baseDamage = globalCfg.getFloat("weapons.bullet.baseDamage", 25.0f);
	float baseSpread = getBaseSpread(globalCfg);

	float radius = cfg.getFloat("radius", 0.05f);
	float hp = cfg.getFloat("hp", 1.0f);
	float damageMultiplier = cfg.getFloat("damageMultiplier", 1.0f);
	float spreadMultiplier = cfg.getFloat("spreadMultiplier", 10.0f);
	int bulletCount = cfg.getInt("bulletCount", 1);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 2.0f);
	float lifespan = cfg.getFloat("lifespan", 10.0f);
	int ammo = cfg.getInt("ammo", 80);
	float reloadTime = cfg.getFloat("reloadTime", 5.5f);
	float cooldown = cfg.getFloat("cooldown", 0.1f);

	t_model_id model = getBulletModel(context);

	entt::entity bulletTemplate = createBulletTemplate(context, cfg);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	context.templateReg.emplace<combat::Damage>(bulletTemplate, combat::Damage{baseDamage * damageMultiplier});
	context.templateReg.emplace<physics::Mass>(bulletTemplate, cfg.getFloat("mass", DEFAULT_MASS));
	context.templateReg.emplace<collision::CollisionBody>(bulletTemplate, collision::CollisionBody{radius});
	context.templateReg.emplace<render::RenderBody>(bulletTemplate, render::RenderBody{model, getWeaponRenderColor(cfg, context.config, "bullet", WHITE), radius});
	context.templateReg.emplace<lifetime::Lifespan>(bulletTemplate, lifetime::Lifespan{lifespan});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(baseSpread * spreadMultiplier);
	weapon.bulletData.bulletCount = bulletCount;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceBulletWeaponCommon(context, entity, context.soundManager.loadSound(cfg, "sound", sound::RANDOM_BULLET_SHOOT));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{static_cast<float>(ammo), static_cast<float>(ammo)});
	context.registry.emplace_or_replace<weapon::AmmoReload>(entity, weapon::AmmoReload{reloadTime});
	context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Machine Gun"));
}

void weapon::emplaceWeaponShotgun(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;

	float baseSpeed = globalCfg.getFloat("weapons.bullet.baseSpeed", 800.0f);
	float baseDamage = globalCfg.getFloat("weapons.bullet.baseDamage", 25.0f);
	float baseSpread = getBaseSpread(globalCfg);

	float radius = cfg.getFloat("radius", 0.025f);
	float hp = cfg.getFloat("hp", 1.0f);
	float damageMultiplier = cfg.getFloat("damageMultiplier", 1.0f);
	float spreadMultiplier = cfg.getFloat("spreadMultiplier", 100.0f);
	int bulletCount = cfg.getInt("bulletCount", 10);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 2.0f);
	float lifespan = cfg.getFloat("lifespan", 5.0f);
	float modelStretch = cfg.getFloat("modelStretch", 0.5f);
	int ammo = cfg.getInt("ammo", 5);
	float reloadTime = cfg.getFloat("reloadTime", 1.5f);
	float cooldown = cfg.getFloat("cooldown", 0.1f);
	float extendFireRequest = cfg.getFloat("extendFireRequest", 1.0f);

	t_model_id model = getBulletModel(context);

	entt::entity bulletTemplate = createBulletTemplate(context, cfg);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	context.templateReg.emplace<combat::Damage>(bulletTemplate, combat::Damage{baseDamage * damageMultiplier});
	context.templateReg.emplace<physics::Mass>(bulletTemplate, cfg.getFloat("mass", DEFAULT_MASS));
	context.templateReg.emplace<collision::CollisionBody>(bulletTemplate, collision::CollisionBody{radius});
	context.templateReg.emplace<render::RenderBody>(bulletTemplate, render::RenderBody{model, getWeaponRenderColor(cfg, context.config, "bullet", WHITE), radius});
	context.templateReg.emplace<lifetime::Lifespan>(bulletTemplate, lifetime::Lifespan{lifespan});
	context.templateReg.emplace_or_replace<render::ModelStrech>(bulletTemplate, render::ModelStrech{modelStretch / (radius * 2)});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(baseSpread * spreadMultiplier);
	weapon.bulletData.bulletCount = bulletCount;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceBulletWeaponCommon(context, entity, context.soundManager.loadSound(cfg, "sound", sound::RANDOM_BULLET_SHOOT));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{static_cast<float>(ammo), static_cast<float>(ammo)});
	context.registry.emplace_or_replace<weapon::AmmoReload>(entity, weapon::AmmoReload{reloadTime});
	context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});
	context.registry.emplace_or_replace<weapon::ExtendFireRequest>(entity, weapon::ExtendFireRequest{extendFireRequest});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Shotgun"));
}

void weapon::emplaceWeaponBigBall(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;

	float baseSpeed = globalCfg.getFloat("weapons.bullet.baseSpeed", 800.0f);
	float baseDamage = globalCfg.getFloat("weapons.bullet.baseDamage", 25.0f);

	float radius = cfg.getFloat("radius", 1.5f);
	float hp = cfg.getFloat("hp", 1000.0f);
	float damageMultiplier = cfg.getFloat("damageMultiplier", 15.0f);
	float spreadMultiplier = cfg.getFloat("spreadMultiplier", 0.0f);
	int bulletCount = cfg.getInt("bulletCount", 1);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 0.25f);
	float lifespan = cfg.getFloat("lifespan", 15.0f);
	int ammo = cfg.getInt("ammo", 1);
	float reloadTime = cfg.getFloat("reloadTime", 7.0f);
	float extendFireRequest = cfg.getFloat("extendFireRequest", 2.0f);
	float chargeTime = cfg.getFloat("chargeTime", 1.0f);

	t_model_id model = context.modelManager.loadModel("assets/Models/asteroid/asteroid_ceres.glb", Vector3{0.36f, 0.36f, 0.38f}, Vector3UnitZ, Vector3{0.5f, 0.75f, 0.5f});
	entt::entity bulletTemplate = createBulletTemplate(context, cfg);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	context.templateReg.emplace<combat::Damage>(bulletTemplate, combat::Damage{baseDamage * damageMultiplier});
	context.templateReg.emplace<physics::Mass>(bulletTemplate, cfg.getFloat("mass", DEFAULT_MASS));
	context.templateReg.emplace<collision::CollisionBody>(bulletTemplate, collision::CollisionBody{radius});
	context.templateReg.emplace<render::RenderBody>(bulletTemplate, render::RenderBody{model, getWeaponRenderColor(cfg, context.config, "bullet", WHITE), radius});
	context.templateReg.emplace<lifetime::Lifespan>(bulletTemplate, lifetime::Lifespan{lifespan});
	context.templateReg.emplace<physics::Rotation>(bulletTemplate);
	context.templateReg.emplace<physics::RotationVelocity>(bulletTemplate, QuaternionFromAxisAngle(Vector3UnitY, PI));
	context.templateReg.emplace_or_replace<effect::HasSimpleTrail>(
		bulletTemplate,
		effect::HasSimpleTrail(
			radius * 0.5f,
			color_utils::getWeaponColor(cfg, context.config, "bullet", "trailColor", GRAY),
			0.25f,
			8,
			1.0f
		)
	);
	context.templateReg.erase<render::ModelStrech>(bulletTemplate);

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = spreadMultiplier;
	weapon.bulletData.bulletCount = bulletCount;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceBulletWeaponCommon(context, entity, context.soundManager.loadSound(cfg, "sound", sound::RANDOM_BULLET_SHOOT));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{0.0f, static_cast<float>(ammo)});
	context.registry.emplace_or_replace<weapon::AmmoReload>(entity, weapon::AmmoReload{reloadTime});
	context.registry.emplace_or_replace<weapon::ExtendFireRequest>(entity, weapon::ExtendFireRequest{extendFireRequest});
	context.registry.emplace_or_replace<weapon::ChargedWeapon>(entity, weapon::ChargedWeapon{chargeTime, ColorAlpha(WHITE, 0.25f)});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Big Ball"));
}

void weapon::emplaceWeaponSniper(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;

	float baseSpeed = globalCfg.getFloat("weapons.bullet.baseSpeed", 800.0f);
	float baseDamage = globalCfg.getFloat("weapons.bullet.baseDamage", 25.0f);
	float baseSpread = getBaseSpread(globalCfg);

	float radius = cfg.getFloat("radius", 0.2f);
	float hp = cfg.getFloat("hp", 50.0f);
	float damageMultiplier = cfg.getFloat("damageMultiplier", 2.5f);
	float spreadMultiplier = cfg.getFloat("spreadMultiplier", 0.01f);
	int bulletCount = cfg.getInt("bulletCount", 1);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 6.0f);
	float lifespan = cfg.getFloat("lifespan", 10.0f);
	float cooldown = cfg.getFloat("cooldown", 1.5f);

	t_model_id model = getBulletModel(context);

	entt::entity bulletTemplate = createBulletTemplate(context, cfg);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	context.templateReg.emplace<combat::Damage>(bulletTemplate, combat::Damage{baseDamage * damageMultiplier});
	context.templateReg.emplace<physics::Mass>(bulletTemplate, cfg.getFloat("mass", DEFAULT_MASS));
	context.templateReg.emplace<collision::CollisionBody>(bulletTemplate, collision::CollisionBody{radius});
	context.templateReg.emplace<render::RenderBody>(bulletTemplate, render::RenderBody{model, getWeaponRenderColor(cfg, context.config, "bullet", WHITE), radius});
	context.templateReg.emplace<lifetime::Lifespan>(bulletTemplate, lifetime::Lifespan{lifespan});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(baseSpread * spreadMultiplier);
	weapon.bulletData.bulletCount = bulletCount;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceBulletWeaponCommon(context, entity, context.soundManager.loadSound(cfg, "sound", sound::RANDOM_BULLET_SHOOT));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Sniper"));
}

void weapon::emplaceWeaponBurstSniper(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;

	float baseSpeed = globalCfg.getFloat("weapons.bullet.baseSpeed", 800.0f);
	float baseDamage = globalCfg.getFloat("weapons.bullet.baseDamage", 25.0f);
	float baseSpread = getBaseSpread(globalCfg);

	float radius = cfg.getFloat("radius", 0.2f);
	float hp = cfg.getFloat("hp", 50.0f);
	float damageMultiplier = cfg.getFloat("damageMultiplier", 2.5f);
	float spreadMultiplier = cfg.getFloat("spreadMultiplier", 5.0f);
	int bulletCount = cfg.getInt("bulletCount", 1);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 6.0f);
	float lifespan = cfg.getFloat("lifespan", 10.0f);
	float cooldown = cfg.getFloat("cooldown", 0.35f);
	int ammo = cfg.getInt("ammo", 20);
	float reloadTime = cfg.getFloat("reloadTime", 12.0f);

	t_model_id model = getBulletModel(context);

	entt::entity bulletTemplate = createBulletTemplate(context, cfg);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	context.templateReg.emplace<combat::Damage>(bulletTemplate, combat::Damage{baseDamage * damageMultiplier});
	context.templateReg.emplace<physics::Mass>(bulletTemplate, cfg.getFloat("mass", DEFAULT_MASS));
	context.templateReg.emplace<collision::CollisionBody>(bulletTemplate, collision::CollisionBody{radius});
	context.templateReg.emplace<render::RenderBody>(bulletTemplate, render::RenderBody{model, getWeaponRenderColor(cfg, context.config, "bullet", WHITE), radius});
	context.templateReg.emplace<lifetime::Lifespan>(bulletTemplate, lifetime::Lifespan{lifespan});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(baseSpread * spreadMultiplier);
	weapon.bulletData.bulletCount = bulletCount;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceBulletWeaponCommon(context, entity, context.soundManager.loadSound(cfg, "sound", sound::RANDOM_BULLET_SHOOT));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});
	context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{static_cast<float>(ammo), static_cast<float>(ammo)});
	context.registry.emplace_or_replace<weapon::AmmoReload>(entity, weapon::AmmoReload{reloadTime});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Burst Sniper"));
}

void weapon::emplaceWeaponBasic(GameContext &context, entt::entity entity, const GameConfig &cfg)
{
	const auto &globalCfg = context.config;

	float baseSpeed = globalCfg.getFloat("weapons.bullet.baseSpeed", 800.0f);
	float baseDamage = globalCfg.getFloat("weapons.bullet.baseDamage", 25.0f);
	float baseSpread = getBaseSpread(globalCfg);

	float radius = cfg.getFloat("radius", 0.075f);
	float hp = cfg.getFloat("hp", 1.0f);
	float damageMultiplier = cfg.getFloat("damageMultiplier", 1.0f);
	float spreadMultiplier = cfg.getFloat("spreadMultiplier", 5.0f);
	int bulletCount = cfg.getInt("bulletCount", 1);
	float speedMultiplier = cfg.getFloat("speedMultiplier", 1.2f);
	float lifespan = cfg.getFloat("lifespan", 10.0f);
	float cooldown = cfg.getFloat("cooldown", 0.25f);
	int ammo = cfg.getInt("ammo", 30);
	float reloadTime = cfg.getFloat("reloadTime", 2.0f);

	t_model_id model = getBulletModel(context);

	entt::entity bulletTemplate = createBulletTemplate(context, cfg);
	context.templateReg.emplace<combat::HP>(bulletTemplate, combat::HP{hp});
	context.templateReg.emplace<combat::Damage>(bulletTemplate, combat::Damage{baseDamage * damageMultiplier});
	context.templateReg.emplace<physics::Mass>(bulletTemplate, cfg.getFloat("mass", DEFAULT_MASS));
	context.templateReg.emplace<collision::CollisionBody>(bulletTemplate, collision::CollisionBody{radius});
	context.templateReg.emplace<render::RenderBody>(bulletTemplate, render::RenderBody{model, getWeaponRenderColor(cfg, context.config, "bullet", WHITE), radius});
	context.templateReg.emplace<lifetime::Lifespan>(bulletTemplate, lifetime::Lifespan{lifespan});

	weapon::Weapon weapon{bulletTemplate};
	weapon.bulletData.spreadSin = std::sin(baseSpread * spreadMultiplier);
	weapon.bulletData.bulletCount = bulletCount;
	weapon.bulletData.speed = baseSpeed * speedMultiplier;

	emplaceBulletWeaponCommon(context, entity, context.soundManager.loadSound(cfg, "sound", sound::RANDOM_BULLET_SHOOT));
	context.registry.emplace_or_replace<weapon::Weapon>(entity, weapon);
	context.registry.emplace_or_replace<weapon::WeaponCooldown>(entity, weapon::WeaponCooldown{cooldown});
	context.registry.emplace_or_replace<weapon::Ammo>(entity, weapon::Ammo{static_cast<float>(ammo), static_cast<float>(ammo)});
	context.registry.emplace_or_replace<weapon::AmmoReload>(entity, weapon::AmmoReload{reloadTime});

	context.registry.emplace_or_replace<weapon::WeaponName>(entity, cfg.getString("name", "Gunner"));
}
