#pragma once

#include "systems/base_system.hpp"
#include "geometry/bbox.hpp"
#include "components/faction.hpp"
#include "raylib.h"
#include <entt.hpp>

struct GameContext;
namespace config { struct Arena; }

namespace systems
{
	class UnitSpawn : public BaseSystem
	{
	public:
		void update(GameContext &context, float dt) override;
		void deployInitialFleet(GameContext &context);
		static geometry::BBox getFactionSpawnBounds(const config::Arena &arena, faction::Faction faction);
		static geometry::BBox getFactionStagingBounds(const config::Arena &arena, faction::Faction faction);
		static void applyFactionTags(GameContext& context, entt::entity entity, faction::Faction faction, Color bodyColor);
	};
} // namespace systems
