#pragma once

#include "systems/base_system.hpp"
#include <random>

struct GameContext;

namespace systems
{
	class WeaponShoot : public BaseSystem
	{
	public:
		void update(GameContext &context, float dt) override;
	private:
		std::mt19937 m_rng{std::random_device{}()};
		void fireRequestPreprocessing(GameContext &context, float dt);
		void assignIsFiringStatus(GameContext &context, float dt);
		void firingStatusPostprocessing(GameContext &context, float dt);
		void shootBullets(GameContext &context, float dt);
	};
} // namespace systems
