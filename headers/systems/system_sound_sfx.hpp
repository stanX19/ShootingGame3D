#pragma once

#include "systems/base_system.hpp"
#include <entt.hpp>

struct GameContext;

namespace systems
{
	class SoundSfx : public BaseSystem
	{
	public:
		void update(GameContext &context, float dt) override;
	private:
		float m_prevSpeed = 0.0f;
		entt::entity m_lastLockOnTarget = entt::null;

		void lockOnSfx(GameContext &context);
	};
} // namespace systems
