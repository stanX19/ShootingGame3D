#include "systems/system_weapon_shoot.hpp"
#include "systems/system_utils.hpp"
#include "game_context.hpp"
#include "entities.hpp"
#include "entt_utils.hpp"
#include "components/physics.hpp"
#include "components/weapon.hpp"
#include "components/identity.hpp"
#include "components/score.hpp"
#include "components/faction.hpp"
#include "components/sound.hpp"
#include "components/collision.hpp"
#include "components/spaceship.hpp"
#include "utils/math_utils.hpp"
#include "utils/vector_rotation_utils.hpp"
#include "events.hpp"
#include <random>

struct BulletShotContext {
	entt::entity shooter;
	entt::entity rootShooter;
	Vector3 pos;
	Vector3 baseDir;
	Vector3 shooterVel;
	faction::FacVal faction;
	float dt;
};

static void emitPlayerShootSound(
	GameContext &context,
	entt::entity rootShooter,
	Vector3 pos,
	const sound::ShootSound *shootSound
) {
	if (rootShooter != context.currentPlayer || shootSound == nullptr || shootSound->id == sound::NONE) {
		return;
	}
	context.dispatcher.enqueue<event::SoundEvent>(event::SoundEvent{
		&context,
		shootSound->id,
		pos,
		shootSound->volume
	});
}

static float computeMuzzleClearance(GameContext &context, entt::entity shooter, entt::entity bulletTemplate) {
	const auto *colBody = context.registry.try_get<collision::CollisionBody>(shooter);
	if (colBody == nullptr) {
		return 0.0f;
	}
	const auto *bulletCol = context.templateReg.try_get<collision::CollisionBody>(bulletTemplate);
	const float bulletRad = (bulletCol != nullptr) ? bulletCol->radius : 0.0f;
	return colBody->radius + bulletRad + 1.0f;
}

static void assignHomingTarget(GameContext &context, entt::entity shooter, entt::entity rootShooter, entt::entity bullet) {
	if (!context.registry.all_of<spaceship::MoveTarget>(bullet)) {
		return;
	}
	const auto *aim = context.registry.try_get<weapon::AimTarget>(shooter);
	if ((aim == nullptr || !aimTargetExists(context, *aim)) && rootShooter != shooter) {
		aim = context.registry.try_get<weapon::AimTarget>(rootShooter);
	}
	if (aim != nullptr && aimTargetExists(context, *aim)) {
		context.registry.get<spaceship::MoveTarget>(bullet).entity = aim->entity;
	}
}

static void spawnProjectile(
	GameContext &context,
	const weapon::Weapon &weapon,
	const BulletShotContext &shot,
	std::mt19937 &rng
) {
	std::uniform_real_distribution<float> spreadDist(0.0f, weapon.bulletData.spreadSin);
	const Vector3 offset = Vector3Normalize(
		Vector3CrossProduct(randomUnitVector3(), Vector3Normalize(shot.baseDir))
	) * spreadDist(rng);
	const Vector3 dir = Vector3Normalize(shot.baseDir + offset);
	const float clearance = computeMuzzleClearance(context, shot.shooter, weapon.bulletTemplate);
	const entt::entity bullet = entt_utils::cloneEntity(context.templateReg, weapon.bulletTemplate, context.registry);
	const Vector3 muzzlePos = shot.pos + dir * (clearance + 0.1f);
	const Vector3 bulletVel = dir * weapon.bulletData.speed + shot.shooterVel;
	context.registry.emplace_or_replace<physics::Position>(bullet, physics::Position{muzzlePos + bulletVel * shot.dt, muzzlePos});
	context.registry.emplace_or_replace<physics::Velocity>(bullet, physics::Velocity{bulletVel});
	context.registry.emplace_or_replace<identity::Owner>(bullet, identity::Owner{shot.rootShooter});
	context.registry.emplace_or_replace<faction::Faction>(bullet, shot.faction);
	assignHomingTarget(context, shot.shooter, shot.rootShooter, bullet);
}

void systems::WeaponShoot::fireRequestPreprocessing(GameContext &context, float dt) {
	// extend fire request
	for (auto [entity, fireRequest] : context.registry.view<weapon::ExtendFireRequest>().each()) {
		fireRequest.timeRemaining -= dt;
	}
	for (auto [entity, weapon, fireRequest] : context.registry.view<weapon::Weapon, weapon::ExtendFireRequest, weapon::tag::FireRequest, weapon::tag::CanFire>().each()) {
		fireRequest.timeRemaining = fireRequest.duration;
	}
	for (auto [entity, weapon, fireDuration] : context.registry.view<weapon::Weapon, weapon::ExtendFireRequest, weapon::tag::CanFire>().each()) {
		if (fireDuration.timeRemaining <= 0.0f)
			continue;
		context.registry.emplace_or_replace<weapon::tag::FireRequest>(entity);
	}

	// collect fire requests from normal firing
	for (auto [entity, weapon, chargedWeapon] : context.registry.view<weapon::Weapon, weapon::ChargedWeapon>(entt::exclude<weapon::tag::FireRequest>).each()) {
		chargedWeapon.currentCharge = 0.0f;
	}
	for (auto [entity, weapon, chargedWeapon] : context.registry.view<weapon::Weapon, weapon::ChargedWeapon, weapon::tag::FireRequest, weapon::tag::CanFire>().each()) {
		if (chargedWeapon.currentCharge < chargedWeapon.totalChargeNeeded) {
			context.registry.remove<weapon::tag::FireRequest>(entity);
			chargedWeapon.currentCharge += dt;
			weapon::Ammo *ammoPtr = context.registry.try_get<weapon::Ammo>(entity);
			if (ammoPtr)
				ammoPtr->value -= chargedWeapon.chargeAmmo * (dt / chargedWeapon.totalChargeNeeded);
		} else { // dont intercept if already fully charged
			chargedWeapon.currentCharge = 0.0f;
		}
	}
}

void systems::WeaponShoot::assignIsFiringStatus(GameContext &context, [[maybe_unused]] float dt) {
	// core fire request processing
	for (auto entity : context.registry.view<weapon::tag::IsWeapon, weapon::tag::FireRequest, weapon::tag::CanFire>()) {
		context.registry.emplace_or_replace<weapon::tag::IsFiring>(entity);
		context.registry.emplace_or_replace<weapon::JustFired>(entity, weapon::JustFired{1});
	}
	for (auto entity : context.registry.view<weapon::tag::IsWeapon, weapon::tag::FireRequest>()) {
		context.registry.remove<weapon::tag::FireRequest>(entity);
	}
}

void systems::WeaponShoot::firingStatusPostprocessing(GameContext &context, float dt) {
	// continue IsFiring status for entities with remaining fire duration
	for (auto [entity, fireDuration] : context.registry.view<weapon::ExtendFireDuration>().each()) {
		fireDuration.timeRemaining -= dt;
	}
	for (auto [entity, weapon, fireDuration] : context.registry.view<weapon::Weapon, weapon::ExtendFireDuration, weapon::tag::IsFiring>().each()) {
		fireDuration.timeRemaining = fireDuration.duration;
	}
	for (auto [entity, weapon, fireDuration] : context.registry.view<weapon::Weapon, weapon::ExtendFireDuration>().each()) {
		if (fireDuration.timeRemaining <= 0.0f)
			continue;
		context.registry.emplace_or_replace<weapon::tag::IsFiring>(entity);
	}
}

void systems::WeaponShoot::shootBullets(GameContext &context, float dt)
{
	auto view = context.registry.view<weapon::Weapon, physics::Position, weapon::AimDirection, weapon::tag::IsFiring>();
	for (const auto entity : view)
	{
		const auto &weapon = view.get<weapon::Weapon>(entity);
		const Vector3 pos = view.get<physics::Position>(entity).value;
		const Vector3 baseDir = view.get<weapon::AimDirection>(entity).value;
		const auto [factPtr, velPtr, ownerPtr, shootSound] =
			context.registry.try_get<const faction::Faction, const physics::Velocity, const identity::Owner, const sound::ShootSound>(entity);
		const faction::FacVal faction = (factPtr != nullptr) ? factPtr->value : faction::FAC_NONE;
		const Vector3 shooterVel = (velPtr != nullptr) ? velPtr->value : Vector3Zeros;
		const entt::entity rootShooter = (ownerPtr != nullptr) ? ownerPtr->root : entity;

		emitPlayerShootSound(context, rootShooter, pos, shootSound);

		const BulletShotContext shot{entity, rootShooter, pos, baseDir, shooterVel, faction, dt};
		for (int i = 0; i < weapon.bulletData.bulletCount; ++i)
		{
			spawnProjectile(context, weapon, shot, m_rng);
		}
	}
}

void systems::WeaponShoot::update(GameContext &context, float dt)
{
	fireRequestPreprocessing(context, dt);
	assignIsFiringStatus(context, dt);
	firingStatusPostprocessing(context, dt);
	shootBullets(context, dt);
}
