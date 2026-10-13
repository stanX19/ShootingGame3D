#ifndef COMPONENTS_IDENTITY_HPP
#define COMPONENTS_IDENTITY_HPP

#include <string>
#include "includes.hpp"

namespace identity {

	struct Name {
		std::string value;
	};

	struct Owner {
		entt::entity root = entt::null;
	};

	namespace tag {
		struct Spaceship {};
		struct Asteroid {};
		struct StaticObstacle {};
	} // namespace tag

} // namespace identity

#endif // COMPONENTS_IDENTITY_HPP
