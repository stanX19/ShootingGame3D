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
	for (auto entity : context.registry.view<weapon::Weapon, weapon::tag::FireRequest, weapon::tag::CanFire>()) {
		context.registry.emplace_or_replace<weapon::tag::IsFiring>(entity);
		context.registry.emplace_or_replace<weapon::JustFired>(entity, weapon::JustFired{1});
	}
	for (auto entity : context.registry.view<weapon::Weapon, weapon::tag::FireRequest>()) {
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

	for (auto entity : view)
	{
		const auto &weapon = view.get<weapon::Weapon>(entity);
		const Vector3 pos = view.get<physics::Position>(entity).value;
		const Vector3 baseDir = view.get<weapon::AimDirection>(entity).value;
		faction::FacVal faction = faction::FAC_NONE;
		if (const faction::Faction *factPtr = context.registry.try_get<faction::Faction>(entity))
			faction = faction | factPtr->value;
		const physics::Velocity *velocityPtr = context.registry.try_get<physics::Velocity>(entity);
		const Vector3 shooterVel = velocityPtr ? velocityPtr->value : Vector3Zeros;

		const auto *shooterOwner = context.registry.try_get<identity::Owner>(entity);
		const entt::entity rootShooter = shooterOwner ? shooterOwner->root : entity;

		// Emit shoot sound if weapon has ShootSound component and belongs to player
		if (rootShooter == context.currentPlayer) {
			if (auto *shootSound = context.registry.try_get<sound::ShootSound>(entity)) {
				if (shootSound->id != sound::NONE) {
					context.dispatcher.enqueue<event::SoundEvent>(event::SoundEvent{
						&context,
						shootSound->id,
						pos,
						shootSound->volume
					});
				}
			}
		}

		for (int i = 0; i < weapon.bulletData.bulletCount; i++)
		{
			std::uniform_real_distribution<float> weaponSpreadDistribution(0, weapon.bulletData.spreadSin);
			const Vector3 offset = Vector3Normalize(
				Vector3CrossProduct(randomUnitVector3(), Vector3Normalize(baseDir))
			) * weaponSpreadDistribution(m_rng);

			const Vector3 dir = Vector3Normalize(baseDir + offset);

			float rad = 0.0f;
			
			if (const auto *colBody = context.registry.try_get<collision::CollisionBody>(entity)) {
				const auto *bulletCol = context.templateReg.try_get<collision::CollisionBody>(weapon.bulletTemplate);
				const float bulletRad = (bulletCol != nullptr) ? bulletCol->radius : 0.0f;
				rad = colBody->radius + bulletRad + 1.0f;
			}

			const entt::entity bullet = entt_utils::cloneEntity(context.templateReg, weapon.bulletTemplate, context.registry);
			const Vector3 muzzlePos = pos + dir * (rad + 0.1f);
			const Vector3 bulletVel = dir * weapon.bulletData.speed + shooterVel;
			context.registry.emplace_or_replace<physics::Position>(bullet, physics::Position{muzzlePos + bulletVel * dt, muzzlePos});
			context.registry.emplace_or_replace<physics::Velocity>(bullet, physics::Velocity{bulletVel});
			context.registry.emplace_or_replace<identity::Owner>(bullet, identity::Owner{rootShooter});
			context.registry.emplace_or_replace<faction::Faction>(bullet, faction);

			if (context.registry.all_of<spaceship::MoveTarget>(bullet)) {
				const auto *aim = context.registry.try_get<weapon::AimTarget>(entity);
				if ((aim == nullptr || !aimTargetExists(context, *aim)) && rootShooter != entity) {
					aim = context.registry.try_get<weapon::AimTarget>(rootShooter);
				}
				if (aim != nullptr && aimTargetExists(context, *aim)) {
					context.registry.get<spaceship::MoveTarget>(bullet).entity = aim->entity;
				}
			}
		}
		context.registry.remove<weapon::tag::IsFiring>(entity);
	}
}

void systems::WeaponShoot::update(GameContext &context, float dt)
{
	fireRequestPreprocessing(context, dt);
	assignIsFiringStatus(context, dt);
	firingStatusPostprocessing(context, dt);
	shootBullets(context, dt);
}
