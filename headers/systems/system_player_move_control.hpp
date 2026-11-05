#pragma once

#include "systems/base_system.hpp"

struct GameContext;

namespace systems
{
	class PlayerMoveControl : public BaseSystem
	{
	public:
		void update(GameContext &context, float dt) override;
	private:
		float m_boostCooldown = 0.0f;
		float m_boostDuration = 0.0f;
	};
} // namespace systems
