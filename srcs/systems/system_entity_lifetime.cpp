#include "systems/system_entity_lifetime.hpp"
#include "game_context.hpp"
#include "entities.hpp"
#include "components/lifetime.hpp"
#include <vector>

void systems::EntityLifetime::update(GameContext &context, float dt) {
	auto view = context.registry.view<lifetime::Lifespan>();
	std::vector<entt::entity> toDestroy;

	for (auto entity : view) {
		lifetime::Lifespan& lifetime = view.get<lifetime::Lifespan>(entity);
		lifetime.value -= dt;

		if (lifetime.value <= 0) {
			toDestroy.push_back(entity);
		}
	}

	for (auto entity : toDestroy) {
		if (context.registry.valid(entity)) {
			spawnDeadBody(context, entity);
			context.registry.destroy(entity);
		}
	}
}