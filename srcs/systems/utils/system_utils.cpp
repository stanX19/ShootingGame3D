#include "systems.hpp"
#include "game_context.hpp"

bool	aimTargetExists(const GameContext &context, const weapon::AimTarget &target) {
	return context.registry.valid(target.entity);
}