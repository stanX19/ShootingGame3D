#include "catch2/catch_amalgamated.hpp"
#include "game_context.hpp"
#include "systems.hpp"
#include "events.hpp"
#include "components/physics.hpp"
#include "components/collision.hpp"
#include "components/weapon.hpp"
#include <vector>

namespace {
	struct CollisionRecorder {
		int count = 0;
		std::vector<event::CollisionEvent> events;

		void onCollision(const event::CollisionEvent &evt) {
			count++;
			events.push_back(evt);
		}
	};
}

TEST_CASE("SingleCollisionPerFrame only collides with earliest target along swept path", "[integration][collision]")
{
	GameContext context;
	CollisionRecorder recorder;
	context.dispatcher.sink<event::CollisionEvent>().connect<&CollisionRecorder::onCollision>(recorder);

	// Target A (near, at x = 100)
	const entt::entity targetA = context.registry.create();
	context.registry.emplace<physics::Position>(targetA, Vector3{100.0f, 0.0f, 0.0f});
	context.registry.emplace<collision::CollisionBody>(targetA, 10.0f);

	// Target B (far, at x = 300)
	const entt::entity targetB = context.registry.create();
	context.registry.emplace<physics::Position>(targetB, Vector3{300.0f, 0.0f, 0.0f});
	context.registry.emplace<collision::CollisionBody>(targetB, 10.0f);

	// Projectile sweeping from x = 0 to x = 500 in one frame
	const entt::entity proj = context.registry.create();
	context.registry.emplace<weapon::tag::Bullet>(proj);
	context.registry.emplace<collision::tag::SingleCollisionPerFrame>(proj);
	context.registry.emplace<collision::CollisionBody>(proj, 1.0f);
	context.registry.emplace<physics::Position>(proj, Vector3{500.0f, 0.0f, 0.0f}, Vector3{0.0f, 0.0f, 0.0f});

	systems::DetectEntityCollision collisionSystem;
	collisionSystem.update(context, 0.016f);
	context.dispatcher.update();

	REQUIRE(recorder.count == 1);
	REQUIRE((recorder.events[0].a.id == targetA || recorder.events[0].b.id == targetA));
	REQUIRE(recorder.events[0].a.id != targetB);
	REQUIRE(recorder.events[0].b.id != targetB);

	// Position of proj should be clamped near targetA impact point (~90-100)
	const auto &pos = context.registry.get<physics::Position>(proj);
	REQUIRE(pos.value.x < 150.0f);
	REQUIRE(pos.value.x >= 80.0f);
}

TEST_CASE("Projectile without SingleCollisionPerFrame pierces multiple targets", "[integration][collision]")
{
	GameContext context;
	CollisionRecorder recorder;
	context.dispatcher.sink<event::CollisionEvent>().connect<&CollisionRecorder::onCollision>(recorder);

	const entt::entity targetA = context.registry.create();
	context.registry.emplace<physics::Position>(targetA, Vector3{100.0f, 0.0f, 0.0f});
	context.registry.emplace<collision::CollisionBody>(targetA, 10.0f);

	const entt::entity targetB = context.registry.create();
	context.registry.emplace<physics::Position>(targetB, Vector3{300.0f, 0.0f, 0.0f});
	context.registry.emplace<collision::CollisionBody>(targetB, 10.0f);

	// Untagged bullet (piercing enabled)
	const entt::entity proj = context.registry.create();
	context.registry.emplace<weapon::tag::Bullet>(proj);
	context.registry.emplace<collision::CollisionBody>(proj, 1.0f);
	context.registry.emplace<physics::Position>(proj, Vector3{500.0f, 0.0f, 0.0f}, Vector3{0.0f, 0.0f, 0.0f});

	systems::DetectEntityCollision collisionSystem;
	collisionSystem.update(context, 0.016f);
	context.dispatcher.update();

	REQUIRE(recorder.count == 2);
}
