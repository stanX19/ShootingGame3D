#include "systems/system_camera_follow_player.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/collision.hpp"
#include "components/identity.hpp"
#include "components/camera.hpp"
#include "components/combat.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <vector>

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

	std::vector<entt::entity> collectSpectatableShips(const GameContext &context, faction::FacVal preferredFaction) {
		std::vector<entt::entity> preferred;
		std::vector<entt::entity> fallback;
		for (const auto &p : context.match.getPilots()) {
			if (!context.registry.valid(p.ship)) {
				continue;
			}
			if (p.faction == preferredFaction) {
				preferred.push_back(p.ship);
			} else {
				fallback.push_back(p.ship);
			}
		}
		return !preferred.empty() ? preferred : fallback;
	}

	int readSpectateCycleInput() {
		if (IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_A) || IsKeyPressed(KEY_LEFT))
			return -1;
		if (IsKeyPressed(KEY_E) || IsKeyPressed(KEY_D) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_TAB))
			return 1;
		return 0;
	}
}

void systems::CameraFollowPlayer::cycleSpectateTarget(GameContext &context, int direction) {
	const match::Pilot *localPilot = context.match.findLocalHumanPilot();
	const faction::FacVal preferredFac = (localPilot != nullptr) ? localPilot->faction : faction::FAC_NONE;
	const std::vector<entt::entity> candidates = collectSpectatableShips(context, preferredFac);
	if (candidates.empty()) {
		context.match.spectateTarget = entt::null;
		return;
	}

	const auto it = std::find(candidates.begin(), candidates.end(), context.match.spectateTarget);
	if (it == candidates.end()) {
		context.match.spectateTarget = candidates.front();
		return;
	}
	if (direction == 0) {
		return;
	}
	const std::ptrdiff_t count = static_cast<std::ptrdiff_t>(candidates.size());
	const std::ptrdiff_t idx = std::distance(candidates.begin(), it);
	const std::ptrdiff_t nextIdx = ((idx + direction) % count + count) % count;
	context.match.spectateTarget = candidates[static_cast<std::size_t>(nextIdx)];
}

void systems::CameraFollowPlayer::applySpectatorOrbitDelta(float deltaYaw, float deltaPitch, float deltaDistance) {
	m_spectateYaw += deltaYaw;
	m_spectatePitch = std::clamp(m_spectatePitch + deltaPitch, -1.35f, 1.35f);
	m_spectateDistance = std::clamp(m_spectateDistance + deltaDistance, 15.0f, 250.0f);
}

void systems::CameraFollowPlayer::updateSpectatorCamera(GameContext &context, float dt) {
	cycleSpectateTarget(context, readSpectateCycleInput());
	if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
		const Vector2 delta = GetMouseDelta();
		applySpectatorOrbitDelta(-delta.x * 0.005f, delta.y * 0.005f, 0.0f);
	}
	const float wheel = GetMouseWheelMove();
	if (wheel != 0.0f) {
		applySpectatorOrbitDelta(0.0f, 0.0f, -wheel * 8.0f);
	}

	Vector3 focusPos = context.config.arena.bounds.getCenter();
	float radiusScale = 1.0f;
	const entt::entity target = context.match.spectateTarget;
	if (target != entt::null && context.registry.valid(target)) {
		const auto [posPtr, colBodyPtr] = context.registry.try_get<const physics::Position, const collision::CollisionBody>(target);
		if (posPtr != nullptr) {
			focusPos = posPtr->value;
		}
		if (colBodyPtr != nullptr) {
			radiusScale = std::max(1.0f, colBodyPtr->radius);
		}
	}

	const float orbitDist = m_spectateDistance * radiusScale;
	const Vector3 offset{
		orbitDist * std::cos(m_spectatePitch) * std::sin(m_spectateYaw),
		orbitDist * std::sin(m_spectatePitch),
		orbitDist * std::cos(m_spectatePitch) * std::cos(m_spectateYaw)
	};
	const float lerp = (dt <= 0.0f) ? 1.0f : (1.0f - std::exp(-10.0f * dt));
	context.mainCamera.position = Vector3Lerp(context.mainCamera.position, focusPos + offset, lerp);
	context.mainCamera.target = Vector3Lerp(context.mainCamera.target, focusPos, lerp);
	context.mainCamera.up = Vector3Lerp(context.mainCamera.up, Vector3{0.0f, 1.0f, 0.0f}, lerp);
	context.mainCamera.fovy = Lerp(context.mainCamera.fovy, 50.0f, lerp);
	context.mainCamera.projection = CAMERA_PERSPECTIVE;
}

void systems::CameraFollowPlayer::update(GameContext &context, float dt) {
	if (!context.registry.valid(context.currentPlayer)) {
		const match::Pilot *localPilot = context.match.findLocalHumanPilot();
		if (localPilot != nullptr && (localPilot->reservesRemaining <= 0 || context.match.isOver())) {
			updateSpectatorCamera(context, dt);
			return;
		}
		context.match.spectateTarget = entt::null;
		return;
	}
	context.match.spectateTarget = entt::null;

	const auto [posPtr, rotPtr, colBodyPtr, cameraComp] =
		context.registry.try_get<const physics::Position, const physics::Rotation, const collision::CollisionBody, camera::UnitCamera>(context.currentPlayer);
	if (!posPtr || !rotPtr)
		return;
	camera::UnitCamera *unitCamera = (cameraComp != nullptr) ? cameraComp : &m_defaultCamera;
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
	
	const float smoothing = unitCamera->lerpExp;
	const float lerp = (dt <= 0.0f) ? 1.0f : (1.0f - std::exp(-smoothing * dt));
	const Vector3 up = getUpVector(rot);

	camera.position = Vector3Lerp(camera.position, desiredPosition, lerp);
	camera.target = Vector3Lerp(camera.target, desiredTarget, lerp);
	camera.up = Vector3Lerp(camera.up, up, lerp * unitCamera->upLerpFactor);
	
	camera.fovy = Lerp(camera.fovy, pov.fovy, lerp);
	camera.projection = CAMERA_PERSPECTIVE;
}

