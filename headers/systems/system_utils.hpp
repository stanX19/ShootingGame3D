#pragma once

#include "components/weapon.hpp"

struct GameContext;

bool aimTargetExists(const GameContext &context, const weapon::AimTarget &target);
