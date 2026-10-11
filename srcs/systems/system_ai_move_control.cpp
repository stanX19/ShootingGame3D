#include "systems.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/identity.hpp"
#include "utils/math_utils.hpp"
#include "utils/vector_rotation_utils.hpp"
#include "utils/algorithm_utils.hpp"
#include <cmath>

static void aiTurnControl(GameContext &context, [[maybe_unused]] float dt)
{
	auto view = context.registry.view<const physics::Position, const physics::Rotation, const physics::Velocity, const spaceship::TurnSpeed, const spaceship::MoveTarget, spaceship::tag::AIMoveControl>();

	for (auto [entity, position, rotation, velocity, turnSpeed, target] : view.each())
	{
		Vector3 targetPos = {0, 0, 0};
		Vector3 targetVel = {0, 0, 0};
		if (context.registry.valid(target.entity) && context.registry.all_of<physics::Position>(target.entity))
			targetPos = context.registry.get<physics::Position>(target.entity).value;
		if (context.registry.valid(target.entity) && context.registry.all_of<physics::Velocity>(target.entity))
			targetVel = context.registry.get<physics::Velocity>(target.entity).value;

		const float speed = Vector3Length(velocity.value);
		const float calcSpeed = speed;
		
		Vector3 targetDir = calculateLeadDirection(position.value, targetPos, targetVel, calcSpeed);
		const float distance = Vector3Distance(position.value, targetPos);
		const float relSpeed = Vector3Length(targetVel - velocity.value);

		constexpr float AVOIDANCE_TIME = 1.0f;
		if (!context.registry.all_of<spaceship::tag::Suicidal>(entity) && distance / relSpeed < AVOIDANCE_TIME) {
			targetDir = Vector3Normalize(Vector3Normalize(position.value - targetPos) + getUpVector(rotation) * 0.9f);
		}

		const Quaternion targetRotation = vector3ToRotation(targetDir);
		spaceship::TargetRotation &tRot = context.registry.get_or_emplace<spaceship::TargetRotation>(entity);
		tRot.value = targetRotation;
	}
}

static void aiSpeedControl(GameContext &context, float dt)
{
	auto view = context.registry.view<const physics::Rotation, const physics::Velocity, const spaceship::MaxSpeed, const spaceship::MoveTarget, spaceship::tag::AIMoveControl>();

	for (auto [entity, rotation, velocity, maxSpeed, target] : view.each())
	{
		const Quaternion targetRotation = rotation.value;
		const Vector3 vel = velocity.value;
		const float speed = Vector3Length(vel);

		const float targetSpeed = maxSpeed.value * (0.5f + 0.5f * (180.0f - angleDifference(targetRotation, rotation.value)) / 180.0f);
		const float newSpeed = Clamp(speed + Clamp(targetSpeed - speed, -20.0f * dt, 20.0f * dt), 0.0f, maxSpeed.value);

		spaceship::TargetVelocity &tVel = context.registry.get_or_emplace<spaceship::TargetVelocity>(entity);
		tVel.value = getForwardVector(rotation) * newSpeed;
	}
}

void systems::AiMoveControl::update(GameContext &context, float dt)
{
	aiTurnControl(context, dt);
	aiSpeedControl(context, dt);
}