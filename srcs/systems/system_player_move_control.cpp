#include "systems/system_player_move_control.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/camera.hpp"
#include "components/warp.hpp"
#include "utils/input_utils.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <iostream>
#include <cmath>

namespace {
	/* 
	P = E * (1-k)
	y = cx + (1-c)x^P
	
	where:
	 y: [0, 1] = output magnitude
	 x: [0, 1] = input magnitude
	 E: [1, inf) = max exponent, higher means more curve
	 c: [0, 1] = minimum gradient, higher means more linear, 1 = completely linear
	 k: (0, 2] = settings sensitivity
	*/ 
	Vector2 applySensitivityCurve(Vector2 mouseDirection, float sensitivity) {
		const float x = Clamp(Vector2Length(mouseDirection), 0.0f, 1.0f);
		const float E = 10.0f;
		const float c = 0.2f;
		const float k = Clamp(sensitivity, 0.01f, 2.0f);

		if (x <= 0.0001f)
			return {0.0f, 0.0f};

		const float P = E * (1 - k);
		const float y = c * x + (1 - c) * powf(x, P);

		return Vector2Normalize(mouseDirection) * y;
	}

	Vector2 getMouseDirectionRelRot(
		const Quaternion &entRot,
		const Camera3D &camera,
		float sensitivity
	) {
		const float mouseUnitRatio = 0.8f;
		Vector2 mouseDirection = getMouseDirectionNormalized(mouseUnitRatio);
		mouseDirection = applySensitivityCurve(mouseDirection, sensitivity);
			
		if (std::abs(mouseDirection.x) < 0.01f && std::abs(mouseDirection.y) < 0.01f) {
			return {0.0f, 0.0f};
		}

		Vector3 entityUp = getUpVector(entRot);
		Vector3 entityRight = getRightVector(entRot);
			
		Vector3 cameraForward = Vector3Normalize(camera.target - camera.position);
		Vector3 cameraRight = Vector3Normalize(Vector3CrossProduct(cameraForward, camera.up));
			
		Vector2 entityFlatUp = Vector2Normalize(Vector2{
			Vector3DotProduct(entityUp, cameraRight),
			-Vector3DotProduct(entityUp, camera.up)
		});

		Vector2 entityFlatRight = Vector2Normalize(Vector2{
			Vector3DotProduct(entityRight, cameraRight),
			-Vector3DotProduct(entityRight, camera.up)
		});
			
		return Vector2{
			-Vector2DotProduct(entityFlatRight, mouseDirection),
			-Vector2DotProduct(entityFlatUp, mouseDirection)
		};
	}

	float calculateTurnSpeed(GameContext &context, float speed, float maxTurnRate, float dt) {
		float turnSpeedDt = maxTurnRate / (1.0f + speed / 100.0f) * dt;
		camera::UnitCamera *unitCamera = context.registry.try_get<camera::UnitCamera>(context.currentPlayer);
		if (unitCamera && unitCamera->isAiming) {
			turnSpeedDt *= 0.075f;
		}
		return turnSpeedDt;
	}
}

// {
// 	if (!context.registry.all_of<Position, Rotation, Velocity, MaxSpeed, TurnSpeed>(context.currentPlayer))
// 		return ;

// 	Position &position = context.registry.get<Position>(context.currentPlayer);
// 	Rotation &rotation = context.registry.get<Rotation>(context.currentPlayer);
// 	Velocity &velocity = context.registry.get<Velocity>(context.currentPlayer);
// 	MaxSpeed &maxSpeed = context.registry.get<MaxSpeed>(context.currentPlayer);
// 	TurnSpeed &turnSpeed = context.registry.get<TurnSpeed>(context.currentPlayer);

// 	Vector3 vel = velocity.value;
// 	// float speed = Vector3Length(vel);  // current speed

// 	// float turnSpeedDt = turnSpeed.value / (1.0f + speed / maxSpeed.value * 5.0f)  * dt;
// 	float turnSpeedDt = turnSpeed.value / 2 * dt;
// 	Quaternion newRotation = rotation.value;
// 	Vector3 fowardVector = getForwardVector(rotation);
// 	Vector3 upVector = getUpVector(rotation);
// 	Vector3 rightVector = getRightVector(rotation);

// 	Vector2 mouseDirection = getMouseDirectionRelRot(rotation.value, camera);
// 	if (std::abs(mouseDirection.x) >= 0.01f) {
// 		newRotation = rotateAroundAxis(newRotation, upVector, -mouseDirection.x * turnSpeedDt);
// 		newRotation = rotateAroundAxis(newRotation, fowardVector, mouseDirection.x * turnSpeedDt * (mouseDirection.y <= -0.0f? 1: 0.2));
// 	}
// 	if (std::abs(mouseDirection.y) >= 0.01f) {
// 		newRotation = rotateAroundAxis(newRotation, rightVector, mouseDirection.y * turnSpeedDt);
// 	}
// 	if (IsKeyDown(KEY_RIGHT))
// 		newRotation = rotateAroundAxis(newRotation, upVector, -turnSpeedDt);
// 	if (IsKeyDown(KEY_LEFT))
// 		newRotation = rotateAroundAxis(newRotation, upVector, turnSpeedDt);
// 	if (IsKeyDown(KEY_UP))
// 		newRotation = rotateAroundAxis(newRotation, rightVector, -turnSpeedDt);
// 	if (IsKeyDown(KEY_DOWN))
// 		newRotation = rotateAroundAxis(newRotation, rightVector, turnSpeedDt);
// 	if (IsKeyDown(KEY_A))
// 		newRotation = rotateAroundAxis(newRotation, fowardVector, -turnSpeedDt);
// 	if (IsKeyDown(KEY_D))
// 		newRotation = rotateAroundAxis(newRotation, fowardVector, turnSpeedDt);
	
// 	// TODO: change to engine thrust component
// 	const float accel = 40.0f;
// 	Vector3 fowardVelocity = fowardVector * Vector3DotProduct(vel, fowardVector);
// 	Vector3 perpendictlarVelocity = vel - fowardVelocity;

// 	// perpendictlarVelocity -= Vector3Normalize(perpendictlarVelocity) * std::min(Vector3Length(perpendictlarVelocity), accel * 0.5f * dt);
// 	if (IsKeyDown(KEY_W) || IsMouseButtonDown(MOUSE_BUTTON_EXTRA) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
// 	{
// 		perpendictlarVelocity = Vector3Zeros;
// 		if (Vector3DotProduct(vel, fowardVector) < 0)
// 			fowardVelocity = Vector3Zeros;
// 		fowardVelocity += fowardVector * accel * dt;
// 	}
// 	else if (IsKeyDown(KEY_S) || IsMouseButtonDown(MOUSE_BUTTON_SIDE) || Vector3Length(fowardVelocity) > maxSpeed.value)
// 	{
// 		fowardVelocity -= fowardVector * accel * dt;
// 	}

// 	// speed = Clamp(speed, 0, maxSpeed.value);

// 	velocity.value = fowardVelocity + perpendictlarVelocity;
// 	rotation.value = newRotation;

// 	// Stay within arena
// 	applySoftBoundary(position, velocity, dt);
// 	entt::entity entity = context.registry.create();

// 	// trail particles
// 	context.registry.emplace<Position>(entity, position);
// 	context.registry.emplace<RenderBody>(entity, context.modelManager.createSphere(), ColorAlpha(SKYBLUE, 0.5), 0.25f);
// 	context.registry.emplace<RadiusExpand>(entity, -0.25f);
// 	context.registry.emplace<Lifespan>(entity, 1.0f);
// }


void systems::PlayerMoveControl::update(GameContext &context, float dt)
{
	if (!context.registry.all_of<physics::Rotation, physics::Velocity, spaceship::MaxSpeed, spaceship::Thruster, physics::Mass, spaceship::tag::PlayerControlledMove>(context.currentPlayer))
		return ;

	if (context.registry.all_of<warp::Warp>(context.currentPlayer)) {
		return;
	}

	physics::Rotation &rotation = context.registry.get<physics::Rotation>(context.currentPlayer);
	physics::Velocity &velocity = context.registry.get<physics::Velocity>(context.currentPlayer);
	spaceship::MaxSpeed &maxSpeed = context.registry.get<spaceship::MaxSpeed>(context.currentPlayer);
	const spaceship::Thruster &thruster = context.registry.get<spaceship::Thruster>(context.currentPlayer);
	const physics::Mass &mass = context.registry.get<physics::Mass>(context.currentPlayer);

	Vector3 vel = velocity.value;
	float speed = Vector3Length(vel);  // current speed

	const float invMass = (mass.value > 0.001f) ? (1.0f / mass.value) : 0.0f;
	const float maxTurnRate = thruster.torqueForce * invMass;
	float turnSpeedDt = calculateTurnSpeed(context, speed, maxTurnRate, dt);
	Quaternion newRotation = rotation.value;
	Vector3 fowardVector = getForwardVector(rotation);
	Vector3 upVector = getUpVector(rotation);
	Vector3 rightVector = getRightVector(rotation);

	Vector2 mouseDirection = getMouseDirectionRelRot(
		rotation.value,
		context.mainCamera,
		context.config.settings.controlSensitivity
	);
	if (std::abs(mouseDirection.x) >= 0.01f) {
		newRotation = rotateAroundAxis(newRotation, upVector, -mouseDirection.x * turnSpeedDt);
		newRotation = rotateAroundAxis(newRotation, fowardVector, mouseDirection.x * turnSpeedDt * (mouseDirection.y <= -0.0f? 1: 0.2));
	}
	if (std::abs(mouseDirection.y) >= 0.01f) {
		newRotation = rotateAroundAxis(newRotation, rightVector, mouseDirection.y * turnSpeedDt);
	}
	if (IsKeyDown(KEY_RIGHT))
		newRotation = rotateAroundAxis(newRotation, upVector, -turnSpeedDt);
	if (IsKeyDown(KEY_LEFT))
		newRotation = rotateAroundAxis(newRotation, upVector, turnSpeedDt);
	if (IsKeyDown(KEY_UP))
		newRotation = rotateAroundAxis(newRotation, rightVector, -turnSpeedDt);
	if (IsKeyDown(KEY_DOWN))
		newRotation = rotateAroundAxis(newRotation, rightVector, turnSpeedDt);
	if (IsKeyDown(KEY_A))
		newRotation = rotateAroundAxis(newRotation, fowardVector, -turnSpeedDt);
	if (IsKeyDown(KEY_D))
		newRotation = rotateAroundAxis(newRotation, fowardVector, turnSpeedDt);
	
	float accel = thruster.forwardForce * invMass;
	if ((IsKeyDown(KEY_LEFT_SHIFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
	&& m_boostCooldown <= 0) {
		m_boostDuration = 0.5f;
		m_boostCooldown = 6.0f;
		context.soundManager.playImmediate(context.config, "sounds.hyperBoost");
	}
	if (m_boostCooldown > 0)
		m_boostCooldown -= dt;
	if (m_boostDuration > 0) {
		m_boostDuration -= dt;
		accel *= 15.0f;
	}

	float speedChange = 0;
	if ((
		(IsKeyDown(KEY_W) || IsMouseButtonDown(MOUSE_BUTTON_EXTRA)
			|| IsMouseButtonDown(MOUSE_BUTTON_RIGHT)))// && speed < maxSpeed.value)
		|| m_boostDuration > 0)
	{
		speedChange += accel * dt;
	}
	else if (IsKeyDown(KEY_S) || IsMouseButtonDown(MOUSE_BUTTON_SIDE) || speed > maxSpeed.value)
	{
		speedChange -= accel * dt;
	}

	// speed = Clamp(speed, 0, maxSpeed.value);

	// Ensure Target components exist
	auto& tVel = context.registry.get_or_emplace<spaceship::TargetVelocity>(context.currentPlayer);
	auto& tRot = context.registry.get_or_emplace<spaceship::TargetRotation>(context.currentPlayer);

	// tVel.value = getForwardVector(newRotation) * (Vector3Length(tVel.value) + speedChange);
	Vector3 newForward = getForwardVector(newRotation);
	// float newSpeed = Vector3DotProduct(velocity.value, newForward) + speedChange;
	float newSpeed = std::max(0.0f, speed + speedChange);
	tVel.value = newForward * newSpeed;
	tRot.value = newRotation;
}
