#pragma once

#include "systems/base_system.hpp"

struct GameContext;

namespace systems
{
	class EntityAnchorRelease : public BaseSystem
	{
	public:
		void update(GameContext &context, float dt) override;
	};
} // namespace systems
