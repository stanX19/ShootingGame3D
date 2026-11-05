#pragma once

#include "systems/base_system.hpp"
#include "components/combat.hpp"
#include "components/faction.hpp"
#include <vector>

struct GameContext;

namespace systems
{
	class TargetPerception : public BaseSystem
	{
	public:
		void update(GameContext &context, float dt) override;
		static const std::vector<combat::Perception::TargetEntry>* getFactionTargets(const GameContext &context, faction::FacVal faction);
	};
} // namespace systems
