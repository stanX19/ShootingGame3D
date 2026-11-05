#pragma once

#include "systems/base_system.hpp"
#include "components/camera.hpp"

struct GameContext;

namespace systems
{
	class CameraFollowPlayer : public BaseSystem
	{
	public:
		void update(GameContext &context, float dt) override;
	private:
		camera::UnitCamera m_defaultCamera{};
	};
} // namespace systems
