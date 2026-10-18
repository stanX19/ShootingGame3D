#include "catch2/catch_amalgamated.hpp"
#include "components/render.hpp"
#include "entt/entt.hpp"

TEST_CASE("render::Glowing component stores color, distance and falloff", "[unit][render][glowing]") {
	const render::Glowing defaultGlow;
	CHECK(defaultGlow.color.r == 255);
	CHECK(defaultGlow.color.g == 255);
	CHECK(defaultGlow.color.b == 255);
	CHECK(defaultGlow.color.a == 255);
	CHECK(defaultGlow.distance == 0.08f);
	CHECK(defaultGlow.falloff == 2.0f);

	const render::Glowing customGlow{GREEN, 0.15f, 3.5f};
	CHECK(customGlow.color.g == GREEN.g);
	CHECK(customGlow.distance == 0.15f);
	CHECK(customGlow.falloff == 3.5f);
}

TEST_CASE("render::Glowing can be attached to ECS registry entities", "[unit][render][glowing]") {
	entt::registry registry;
	const entt::entity e = registry.create();
	registry.emplace<render::Glowing>(e, SKYBLUE, 0.05f, 1.8f);

	REQUIRE(registry.all_of<render::Glowing>(e));
	const auto &glow = registry.get<render::Glowing>(e);
	CHECK(glow.color.r == SKYBLUE.r);
	CHECK(glow.distance == 0.05f);
	CHECK(glow.falloff == 1.8f);
}

TEST_CASE("render::tag::Transparent can be attached to ECS registry entities", "[unit][render][transparent]") {
	entt::registry registry;
	const entt::entity e = registry.create();
	registry.emplace<render::tag::Transparent>(e);
	CHECK(registry.all_of<render::tag::Transparent>(e));
}

