#ifndef COMPONENTS_SPACESHIP_HPP
#define COMPONENTS_SPACESHIP_HPP

#include "includes.hpp"

namespace spaceship {

	struct MaxSpeed {
		float value;
	};

	struct Thruster {
		float forwardForce = 0.0f;
		float torqueForce = 0.0f;
	};

	struct TargetVelocity {
		Vector3 value = {0, 0, 0};
		float lerpSpeed = 30.0f;
	};

	struct TargetRotation {
		Quaternion value = QuaternionIdentity();
		float slerpSpeed = 30.0f;
	};

	struct MoveTarget {
		entt::entity entity = entt::null;
	};

	struct AIMoveControl {
		enum class Type {
			SPACESHIP,
			MISSILE,
			MISSILE_SUICIDAL = MISSILE,
			OBSTACLE_AVOIDANCE,
			PURSUIT_AVOIDANCE
		};
		Type value = Type::PURSUIT_AVOIDANCE;
	};

	namespace tag {
		struct PlayerControlledMove {};
	} // namespace tag

} // namespace spaceship

#endif // COMPONENTS_SPACESHIP_HPP
