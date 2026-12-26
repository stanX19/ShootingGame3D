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
		void cycleSpectateTarget(GameContext &context, int direction);
		void applySpectatorOrbitDelta(float deltaYaw, float deltaPitch, float deltaDistance);

	private:
		void updateSpectatorCamera(GameContext &context, float dt);
		camera::UnitCamera m_defaultCamera{};
		float m_spectateYaw = 0.0f;
		float m_spectatePitch = 0.35f;
		float m_spectateDistance = 45.0f;
	};
} // namespace systems
