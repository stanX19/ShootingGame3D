#pragma once

#include "systems/base_system.hpp"
#include "geometry/bbox.hpp"
#include "classes/hud_manager.hpp"
#include <entt.hpp>

struct GameContext;

namespace systems
{
	class WarpStagingSystem : public BaseSystem
	{
	public:
		void update(GameContext &context, float dt) override;
		static Vector3 calculateWarpDropPoint(
			const GameContext &context,
			Vector3 origin,
			Vector3 direction,
			const geometry::BBox &bounds,
			float shipRadius,
			float safeDistance = 70.0f,
			entt::entity ignoreEntity = entt::null
		);
	private:
		ToastHandle m_stagingToast{};
	};
} // namespace systems
