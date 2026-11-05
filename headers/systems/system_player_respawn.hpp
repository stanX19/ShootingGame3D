#pragma once

#include "systems/base_system.hpp"
#include "classes/hud_manager.hpp"

struct GameContext;

namespace systems
{
	class PlayerRespawn : public BaseSystem
	{
	public:
		void update(GameContext &context, float dt) override;
	private:
		float m_deathTimer = 0.0f;
		ToastHandle m_redeployToast{};
	};
} // namespace systems
