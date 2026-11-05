#include "systems/system_player_shoot_control.hpp"
#include "game_context.hpp"
#include "components/weapon.hpp"
#include "components/warp.hpp"
#include <array>
#include <vector>

namespace {
	void setFireRequestStatus(entt::registry &registry, entt::entity entity, bool isFiring) {
		if (isFiring)
			registry.emplace_or_replace<weapon::tag::FireRequest>(entity);
	}

	static constexpr std::array<KeyboardKey, 10> numberKeys = {
        KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR,
        KEY_FIVE, KEY_SIX, KEY_SEVEN, KEY_EIGHT,
		KEY_NINE, KEY_ZERO
    };
}

void systems::PlayerShootControl::update(GameContext &context, [[maybe_unused]] float dt) {
	auto playerView = context.registry.view<weapon::tag::PlayerControlledFire>();
	auto weaponView = context.registry.view<weapon::WeaponParent, weapon::tag::IsWeapon>();

	for (auto player : playerView)
	{
		if (context.registry.all_of<warp::Warp>(player)) {
			continue;
		}

		std::vector<entt::entity> weaponEntities;

		bool globalFire = IsKeyDown(KEY_SPACE) || IsMouseButtonDown(MOUSE_LEFT_BUTTON);

		if (context.registry.valid(player) && context.registry.all_of<weapon::tag::IsWeapon>(player)) {
			weaponEntities.push_back(player);
		}
		for (auto [weaponEntity, weaponParent] : weaponView.each())
		{
			if (weaponParent.parent == player)
				weaponEntities.push_back(weaponEntity);
		}
		for (size_t i = 0; i < weaponEntities.size(); ++i) {
			bool shouldFire = globalFire;
			bool numberKeyPressed = (i < numberKeys.size() && IsKeyDown(numberKeys[i]));

			if (context.registry.all_of<weapon::tag::IsSpecialWeapon>(weaponEntities[i]))
				shouldFire = IsKeyDown(KEY_E);
			setFireRequestStatus(context.registry, weaponEntities[i], shouldFire || numberKeyPressed);
		}
	}
}
