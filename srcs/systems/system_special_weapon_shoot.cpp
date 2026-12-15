#include "systems/system_special_weapon_shoot.hpp"
#include "game_context.hpp"
#include "events.hpp"
#include "components/weapon.hpp"
#include "components/physics.hpp"
#include "components/combat.hpp"
#include "components/identity.hpp"
#include "components/sound.hpp"
#include "components/warp.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <algorithm>

static void emitSpecialActivationSound(GameContext &context, entt::entity entity) {
	const auto [ownerPtr, shootSound, posPtr] =
		context.registry.try_get<const identity::Owner, const sound::ShootSound, const physics::Position>(entity);
	const entt::entity rootShooter = (ownerPtr != nullptr) ? ownerPtr->root : entity;
	if (rootShooter != context.currentPlayer || shootSound == nullptr || shootSound->id == sound::NONE) {
		return;
	}
	const Vector3 soundPos = (posPtr != nullptr) ? posPtr->value : context.mainCamera.position;
	context.dispatcher.enqueue<event::SoundEvent>(event::SoundEvent{
		&context,
		shootSound->id,
		soundPos,
		shootSound->volume
	});
}

static void updateShortWarp(GameContext &context) {
	const auto view = context.registry.view<const weapon::ShortWarpAbility, const weapon::JustFired, const physics::Position, const physics::Rotation>();
	for (const auto [entity, ability, justFired, pos, rot] : view.each()) {
		(void)justFired;
		const Vector3 forward = getForwardVector(rot.value);
		const Vector3 dest = pos.value + forward * ability.distance;
		const auto *velPtr = context.registry.try_get<const physics::Velocity>(entity);
		const float exitSpeed = (velPtr != nullptr) ? Vector3Length(velPtr->value) : 0.0f;
		context.registry.emplace_or_replace<warp::Warp>(
			entity,
			warp::Warp(dest, forward, ability.speed, ability.accelTime, exitSpeed)
		);
		emitSpecialActivationSound(context, entity);
	}
}

static void updateRepairPulse(GameContext &context) {
	const auto view = context.registry.view<const weapon::RepairPulseAbility, const weapon::JustFired>();
	for (const auto [entity, ability, justFired] : view.each()) {
		(void)justFired;
		const auto [hp, shield] = context.registry.try_get<combat::HP, combat::EnergyShield>(entity);
		if (hp != nullptr) {
			hp->value = std::min(hp->maxValue, hp->value + ability.repairHp);
		}
		if (shield != nullptr) {
			shield->hp = std::min(shield->maxHp, shield->hp + ability.repairShield);
		}
		emitSpecialActivationSound(context, entity);
	}
}

void systems::SpecialWeaponShoot::update(GameContext &context, [[maybe_unused]] float dt) {
	updateShortWarp(context);
	updateRepairPulse(context);
}
