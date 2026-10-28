#include "entities.hpp"
#include "entities/asteroid.hpp"
#include "utils.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

geometry::BBox getAsteroidDisappearBound(const GameContext &context) {
	return context.config.arena.bounds.expanded(Vector3Length(context.config.arena.bounds.getHalfExtents()) * 0.5f);
}

Vector3 getArenaSizeVec(const GameContext &context) {
	return context.config.arena.bounds.getHalfExtents() * 1.5f;
}

static Color getRandomAsteroidColor() {
	constexpr int baseVal = 175;
	const unsigned char brightness = static_cast<unsigned char>(GetRandomValue(baseVal + 5, baseVal + 55));
	return Color{brightness, brightness, brightness, 255};
}

float computeAsteroidMass(const float rad) {
	constexpr float refRad = 100.0f;
	constexpr float refMass = 100000000.0f;
	const float ratio = rad / refRad;
	return refMass * (ratio * ratio * ratio);
}

entt::entity spawnBaseAsteroid(
	GameContext &context,
	const float rad,
	const std::string &modelPath,
	const float damageVal,
	const float massVal,
	const float rotLerp
) {
	const t_model_id asteroidModel = context.modelManager.loadModel(modelPath);
	const t_collision_mesh_id asteroidCollisionModel = context.collisionBodyManager.loadCollisionModel(context, asteroidModel);

	const entt::entity asteroid = context.registry.create();
	context.registry.emplace<physics::Rotation>(asteroid, randomRotation());
	context.registry.emplace<physics::RotationVelocity>(asteroid, QuaternionNlerp(QuaternionIdentity(), randomRotation(), rotLerp));
	context.registry.emplace<combat::Damage>(asteroid, damageVal);
	context.registry.emplace<identity::tag::Asteroid>(asteroid);
	context.registry.emplace<render::tag::Shaded>(asteroid);
	context.registry.emplace<render::tag::RotationSyncModel>(asteroid);
	context.registry.emplace<collision::CollisionBody>(asteroid, rad);
	context.registry.emplace<collision::CollisionBodyModel>(asteroid, asteroidCollisionModel);
	context.registry.emplace<render::RenderBody>(asteroid, render::RenderBody{
		asteroidModel, getRandomAsteroidColor(), rad
	});
	context.registry.emplace<physics::Mass>(asteroid, massVal);
	return asteroid;
}

void spawnAsteroid(GameContext &context, const Vector3 &pos, const Vector3 &dir)
{
	const float minRad = context.config.getFloat("units.asteroid.radiusMin", 7.5f);
	const float maxRad = context.config.getFloat("units.asteroid.radiusMax", 15.0f);
	const float factor = static_cast<float>(GetRandomValue(0, 100)) / 100.0f;
	const float rad = minRad + factor * (maxRad - minRad);
	spawnAsteroid(context, pos, dir, rad);
}

void spawnAsteroid(GameContext &context, const Vector3 &pos, const Vector3 &dir, float rad)
{
	const float minSpeed = context.config.getFloat("units.asteroid.speedMin", 50.0f);
	const float maxSpeed = context.config.getFloat("units.asteroid.speedMax", 90.0f);
	const float speedFactor = static_cast<float>(GetRandomValue(0, 100)) / 100.0f;
	const float speed = minSpeed + speedFactor * (maxSpeed - minSpeed);
	const std::string modelPath = context.config.getString(
		"units.asteroid.modelPath",
		"assets/Models/asteroid/asteroid_big.obj"
	);
	const float damageVal = context.config.getFloat("units.asteroid.damage", 100.0f);

	const entt::entity asteroid = spawnBaseAsteroid(context, rad, modelPath, damageVal, computeAsteroidMass(rad));
	context.registry.emplace<physics::Position>(asteroid, pos);
	context.registry.emplace<physics::Velocity>(asteroid, Vector3Normalize(dir) * speed);
	context.registry.emplace<lifetime::DisappearBound>(asteroid, getAsteroidDisappearBound(context));
}

void spawnRingAsteroid(GameContext &context, const Vector3 &pos, const Vector3 &dir)
{
	const float rmin = context.config.getFloat("units.asteroid.ringRadiusMin", 740.0f);
	const float rmax = context.config.getFloat("units.asteroid.ringRadiusMax", 1000.0f);
	const float radius = GetRandomValue(static_cast<int>(rmin * 100), static_cast<int>(rmax * 100)) / 100.0f;
	const Vector3 ringNormal = Vector3Normalize(randomUnitVector3());
	spawnRingAsteroid(context, pos, dir, radius, ringNormal, 10);
}

void spawnRingAsteroid(GameContext &context, const Vector3 &center, const Vector3 &dir, float radius, const Vector3 &ringNormal, int numAsteroids)
{
	const float arenaRadius = Vector3Length(context.config.arena.bounds.getHalfExtents());
	const float speed = static_cast<float>(GetRandomValue(3, static_cast<int>(10 * arenaRadius / 200.0f)));
	const std::string modelPath = context.config.getString(
		"units.asteroid.modelPath",
		"assets/Models/asteroid/asteroid_big.obj"
	);
	const float damageVal = context.config.getFloat("units.asteroid.damage", 100.0f);

	Vector3 u, v;
	if (std::abs(ringNormal.x) < 0.9f)
		u = Vector3Normalize(Vector3CrossProduct(ringNormal, Vector3{1, 0, 0}));
	else
		u = Vector3Normalize(Vector3CrossProduct(ringNormal, Vector3{0, 1, 0}));
	v = Vector3CrossProduct(ringNormal, u);
	const float asteroidRadiusAvg = (2 * PI * radius) / numAsteroids / 2 * 0.75f;
	const int totalAsteroids = numAsteroids + 10;

	for (int i = 0; i < totalAsteroids; i++)
	{
		const float angle = ((float)i / totalAsteroids) * 2 * PI + GetRandomValue(-30, 30) * DEG2RAD;
		const float asteroidRadius = asteroidRadiusAvg * (GetRandomValue(10, 100) / 100.0f);
		const float radialOffset = GetRandomValue(-50, 50) / 100.0f * radius;
		const Vector3 ringOffset = u * (cos(angle) * (radius + radialOffset)) + v * (sin(angle) * (radius + radialOffset));

		const float verticalOffset = GetRandomValue(-50, 50) / 100.0f * radius;
		const Vector3 ringPos = center + ringOffset + ringNormal * verticalOffset;

		const entt::entity asteroid = spawnBaseAsteroid(context, asteroidRadius, modelPath, damageVal, computeAsteroidMass(asteroidRadius));
		context.registry.emplace<physics::Position>(asteroid, ringPos);
		context.registry.emplace<physics::Velocity>(asteroid, Vector3Normalize(dir) * speed);
		context.registry.emplace<lifetime::DisappearBound>(asteroid, getAsteroidDisappearBound(context));
	}
}
