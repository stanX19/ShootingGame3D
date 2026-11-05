#include "systems/system_camera_follow_player.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/collision.hpp"
#include "components/identity.hpp"
#include "components/camera.hpp"
#include "components/combat.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <cmath>
#include <iostream>

namespace {
	entt::entity findClosestVisibleEntity(
		const combat::Perception &perception,
		entt::entity selfEntity,
		const Vector3 &playerPos,
		const Vector3 &playerForward,
		float &outClosestDist
	) {
		float closestDist = 1e9f;
		float closestAngle = std::cos(1.0f * DEG2RAD);
		entt::entity closestEntity = entt::null;

		for (const auto &[otherEntity, otherPos] : perception.visible) {
			if (otherEntity == selfEntity) {
				continue;
			}
			const Vector3 toOther = otherPos - playerPos;
			const Vector3 toOtherDir = Vector3Normalize(toOther);
			const float dot = Vector3DotProduct(playerForward, toOtherDir);
			if (dot < closestAngle) {
				continue;
			}
			closestAngle = dot;
			closestDist = Vector3Length(toOther);
			closestEntity = otherEntity;
		}

		outClosestDist = closestDist;
		return closestEntity;
	}

	camera::CameraPOV getAimModePOV(GameContext &context, entt::entity entity, camera::CameraPOV defaultPOV) {
		if (!context.registry.valid(entity) || !context.registry.all_of<physics::Position, physics::Rotation>(entity)) {
			return defaultPOV;
		}
		const auto *perception = context.registry.try_get<combat::Perception>(entity);
		if (perception == nullptr) {
			return defaultPOV;
		}

		const Vector3 playerPos = context.registry.get<physics::Position>(entity).value;
		const Quaternion playerRot = context.registry.get<physics::Rotation>(entity).value;
		const Vector3 playerForward = getForwardVector(playerRot);

		float closestDist = 0.0f;
		const entt::entity closestEntity = findClosestVisibleEntity(*perception, entity, playerPos, playerForward, closestDist);
		if (closestEntity == entt::null) {
			return defaultPOV;
		}

		return camera::CameraPOV{
			.positionOffset = {0.0f, 0.0f, closestDist * 0.9f},
			.targetOffset = {0.0f, 0.0f, closestDist * 1.0f},
			.fovy = 30.0f
		};
	}
}

void systems::CameraFollowPlayer::update(GameContext &context, float dt) {
	if (!context.registry.valid(context.currentPlayer))
		return;

	auto [posPtr, rotPtr, colBodyPtr] = context.registry.try_get<physics::Position, physics::Rotation, collision::CollisionBody>(context.currentPlayer);
	if (!posPtr || !rotPtr)
		return;
	camera::UnitCamera *unitCamera = &m_defaultCamera;
	if (auto cameraComp = context.registry.try_get<camera::UnitCamera>(context.currentPlayer))
		unitCamera = cameraComp;
	const physics::Position& pos = *posPtr;
	const physics::Rotation& rot = *rotPtr;
	Camera3D& camera = context.mainCamera;
	
	float scroll = GetMouseWheelMove();
	if (scroll > 0.0f) {
		unitCamera->isAiming = true;
	} else if (scroll < 0.0f) {
		unitCamera->isAiming = false;
	}
	
	bool lookback = IsKeyDown(KEY_F);
	
	// Select POV based on lookback and aim state
	camera::CameraPOV pov;
	float scale = 1.0f;
	const auto *customPOV = context.registry.try_get<camera::CustomCameraPOV>(context.currentPlayer);
	if (customPOV != nullptr) {
		pov.positionOffset = customPOV->positionOffset;
		pov.targetOffset = customPOV->targetOffset;
		pov.fovy = customPOV->fovy;
	} else if (lookback) {
		pov = unitCamera->lookBackPOV;
	} else if (unitCamera->isAiming) {
		pov = getAimModePOV(context, context.currentPlayer, unitCamera->aimPOV);
	} else {
		pov = unitCamera->mainPOV;
		if (colBodyPtr) {
			scale = colBodyPtr->radius;
		}
		const auto *velPtr = context.registry.try_get<physics::Velocity>(context.currentPlayer);
		if (velPtr != nullptr) {
			const float currentSpeed = Vector3Length(velPtr->value);
			const float speedScale = (context.config.warp.speed > 0.0f) ? context.config.warp.speed : 3500.0f;
			const float fovSlope = (context.config.warp.fov - 45.0f) / speedScale;
			const float targetFov = 45.0f + currentSpeed * fovSlope;
			pov.fovy = Clamp(targetFov, 45.0f, 179.0f);
		}
	}

	Vector3 desiredPosition = Vector3RotateByQuaternion(pov.positionOffset, rot.value) * scale + pos.value;
	Vector3 desiredTarget = Vector3RotateByQuaternion(pov.targetOffset, rot.value) * scale + pos.value;
	
	float smoothing = unitCamera->lerpExp;
	float lerp = 1.0f - std::exp(-smoothing * dt);
	Vector3 up = getUpVector(rot);

	camera.position = Vector3Lerp(camera.position, desiredPosition, lerp);
	camera.target = Vector3Lerp(camera.target, desiredTarget, lerp);
	camera.up = Vector3Lerp(camera.up, up, lerp * unitCamera->upLerpFactor);
	
	camera.fovy = Lerp(camera.fovy, pov.fovy, lerp);
	camera.projection = CAMERA_PERSPECTIVE;
}

