#ifndef COMPONENTS_ANCHOR_HPP
#define COMPONENTS_ANCHOR_HPP

#include "includes.hpp"

namespace anchor {

	struct PositionAnchor {
		entt::entity parent;
		Vector3 relpos;
	};

	struct RotationAnchor {
		entt::entity parent;
		Quaternion relrot = QuaternionUnitX;
	};

	struct DeathAnchor {
		entt::entity parent;
		float delay;
	};

	namespace tag {
		struct GetVelOnAnchorDeath {};
	} // namespace tag

} // namespace anchor

#endif // COMPONENTS_ANCHOR_HPP
