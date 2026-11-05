#pragma once

#include "systems/base_system.hpp"

struct GameContext;

namespace systems
{
	class PlayerShootControl : public BaseSystem
	{
	public:
		void update(GameContext &context, float dt) override;
	};
} // namespace systems
