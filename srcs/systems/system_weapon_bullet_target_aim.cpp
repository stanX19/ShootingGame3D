#include "systems/system_weapon_bullet_target_aim.hpp"
#include "systems/system_utils.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/weapon.hpp"
#include "utils/math_utils.hpp"
#include "utils/vector_rotation_utils.hpp"
#include "utils/algorithm_utils.hpp"
#include <iostream>

void systems::BulletTargetAim::update(GameContext &context, [[maybe_unused]] float dt)
{
	auto view = context.registry.view<physics::Position, weapon::AimDirection, weapon::AimTarget, weapon::Weapon>();

	for (auto entity : view)
	{
		physics::Position &position = view.get<physics::Position>(entity);
		weapon::AimDirection &aimDirection = view.get<weapon::AimDirection>(entity);
		weapon::AimTarget &aimTarget = view.get<weapon::AimTarget>(entity);
		weapon::Weapon &bulletWeapon = view.get<weapon::Weapon>(entity);
		
		Vector3 targetedAimDir = aimDirection.value;
		physics::Velocity *velocityPtr = context.registry.try_get<physics::Velocity>(entity);
		Vector3 shooterVel = velocityPtr ? velocityPtr->value : Vector3Zeros;
		float lerpFactor = 0.4f;

		if (aimTargetExists(context, aimTarget) && context.registry.all_of<physics::Position>(aimTarget.entity))
		{
			Vector3 relVel = shooterVel * -1;

			if (context.registry.all_of<physics::Velocity>(aimTarget.entity)) {
				relVel += context.registry.get<physics::Velocity>(aimTarget.entity).value;
			}

			targetedAimDir = calculateLeadDirection(
				position.value,
				context.registry.get<physics::Position>(aimTarget.entity).value,
				relVel,
				bulletWeapon.bulletData.speed
			);
		} else if (context.registry.all_of<physics::Rotation>(entity)) {
			targetedAimDir = getForwardVector(context.registry.get<physics::Rotation>(entity));
			lerpFactor = 0.05f;
		}

		auto [prevRotPtr, currRotPtr] = context.registry.try_get<physics::PrevRotation, physics::Rotation>(entity);
		if (!prevRotPtr || !currRotPtr) {
			aimDirection.value = targetedAimDir;
			continue;
		}
		Vector3 prevRotVec = Vector3RotateByQuaternion(Vector3UnitZ, prevRotPtr->value);
		Vector3 currRotVec = Vector3RotateByQuaternion(Vector3UnitZ, currRotPtr->value);
		Quaternion originalRelRot = QuaternionFromVector3ToVector3(prevRotVec, aimDirection.value);
		Quaternion targetRelRot = QuaternionFromVector3ToVector3(currRotVec, targetedAimDir);
		Quaternion newRelRot = QuaternionLerp(originalRelRot, targetRelRot, lerpFactor);
		aimDirection.value = Vector3RotateByQuaternion(currRotVec, newRelRot);
	}
}
