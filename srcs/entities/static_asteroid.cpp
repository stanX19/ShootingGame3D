#include "entities.hpp"
#include "entities/asteroid.hpp"
#include "utils.hpp"
#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

static constexpr float CORRIDOR_MAX_X = 1000.0f;
static constexpr float CORRIDOR_MAX_Y = 300.0f;
static constexpr float CORRIDOR_MAX_Z = 550.0f;
static constexpr float MIN_ORIGIN_CLEARANCE = 200.0f;
static constexpr float MIN_ROCK_GAP = 25.0f;

struct PlacedRock {
	Vector3 pos = Vector3Zeros;
	float rad = 0.0f;
	int sizeCategory = 0;
};

struct CategoryDef {
	std::string name;
	int sizeCategory = 0;
	float minSize = 20.0f;
	float maxSize = 40.0f;
	int budget = 0;
	std::string modelPath;
	float damage = 50.0f;
};

static bool isPlacementValid(
	const Vector3 pos,
	const float rad,
	const std::vector<PlacedRock> &placed
) {
	if (Vector3Length(pos) < MIN_ORIGIN_CLEARANCE) {
		return false;
	}
	if (std::abs(pos.x) > CORRIDOR_MAX_X || std::abs(pos.y) > CORRIDOR_MAX_Y || std::abs(pos.z) > CORRIDOR_MAX_Z) {
		return false;
	}
	for (const auto &other : placed) {
		const float requiredDist = rad + other.rad + MIN_ROCK_GAP;
		if (Vector3Distance(pos, other.pos) < requiredDist) {
			return false;
		}
	}
	return true;
}

class AsteroidRng {
public:
	explicit AsteroidRng(const uint32_t seed)
		: m_rng(seed == 0 ? std::random_device{}() : seed) {}

	float getFloat(const float minVal, const float maxVal) {
		std::uniform_real_distribution<float> dist(minVal, maxVal);
		return dist(m_rng);
	}

	int getInt(const int minVal, const int maxVal) {
		std::uniform_int_distribution<int> dist(minVal, maxVal);
		return dist(m_rng);
	}

	Vector3 getUnitVector3() {
		std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
		for (int attempt = 0; attempt < 20; ++attempt) {
			const Vector3 v{dist(m_rng), dist(m_rng), dist(m_rng)};
			const float lenSqr = Vector3LengthSqr(v);
			if (lenSqr > 0.0001f && lenSqr <= 1.0f) {
				return Vector3Normalize(v);
			}
		}
		return Vector3{0.0f, 1.0f, 0.0f};
	}

	Vector3 getQuadrantPos(const float signX, const float signZ) {
		return Vector3{
			signX * getFloat(MIN_ORIGIN_CLEARANCE, CORRIDOR_MAX_X),
			getFloat(-CORRIDOR_MAX_Y, CORRIDOR_MAX_Y),
			signZ * getFloat(MIN_ORIGIN_CLEARANCE, CORRIDOR_MAX_Z)
		};
	}

	Vector3 getRandomCorridorPos() {
		return Vector3{
			getFloat(-CORRIDOR_MAX_X, CORRIDOR_MAX_X),
			getFloat(-CORRIDOR_MAX_Y, CORRIDOR_MAX_Y),
			getFloat(-CORRIDOR_MAX_Z, CORRIDOR_MAX_Z)
		};
	}

private:
	std::mt19937 m_rng;
};

static bool tryFindQuadrantRootPosition(
	AsteroidRng &rng,
	const float rad,
	const float signX,
	const float signZ,
	const std::vector<PlacedRock> &placed,
	Vector3 &outPos
) {
	constexpr int MAX_ATTEMPTS = 50;
	for (int i = 0; i < MAX_ATTEMPTS; ++i) {
		const Vector3 candidate = rng.getQuadrantPos(signX, signZ);
		if (!isPlacementValid(candidate, rad, placed)) {
			continue;
		}
		outPos = candidate;
		return true;
	}
	return false;
}

static bool tryFindRootPosition(
	AsteroidRng &rng,
	const float rad,
	const std::vector<PlacedRock> &placed,
	Vector3 &outPos
) {
	constexpr int MAX_ATTEMPTS = 50;
	for (int i = 0; i < MAX_ATTEMPTS; ++i) {
		const Vector3 candidate = rng.getRandomCorridorPos();
		if (!isPlacementValid(candidate, rad, placed)) {
			continue;
		}
		outPos = candidate;
		return true;
	}
	return false;
}

static bool tryFindClusteredPosition(
	AsteroidRng &rng,
	const Vector3 parentPos,
	const float parentRad,
	const float childRad,
	const std::vector<PlacedRock> &placed,
	Vector3 &outPos
) {
	constexpr int MAX_ATTEMPTS = 30;
	for (int i = 0; i < MAX_ATTEMPTS; ++i) {
		const Vector3 dir = rng.getUnitVector3();
		const float gap = rng.getFloat(25.0f, 45.0f);
		const Vector3 candidate = parentPos + dir * (parentRad + childRad + gap);
		if (!isPlacementValid(candidate, childRad, placed)) {
			continue;
		}
		outPos = candidate;
		return true;
	}
	return false;
}

static void spawnAndRecordRock(
	GameContext &context,
	const Vector3 pos,
	const float rad,
	const int sizeCat,
	const std::string &modelPath,
	const float damage,
	std::vector<PlacedRock> &placed
) {
	spawnStaticAsteroid(context, pos, rad, modelPath, damage);
	placed.push_back(PlacedRock{pos, rad, sizeCat});
}

static void spreadRootSiblings(
	GameContext &context,
	AsteroidRng &rng,
	CategoryDef &cat,
	const Vector3 rootPos,
	const float rootRad,
	std::vector<PlacedRock> &placed
) {
	const int count = std::min(cat.budget, rng.getInt(1, 3));
	for (int s = 0; s < count; ++s) {
		const float childRad = rng.getFloat(cat.minSize, cat.maxSize);
		Vector3 childPos = Vector3Zeros;
		if (!tryFindClusteredPosition(rng, rootPos, rootRad, childRad, placed, childPos)) {
			continue;
		}
		spawnAndRecordRock(context, childPos, childRad, cat.sizeCategory, cat.modelPath, cat.damage, placed);
		cat.budget--;
	}
}

static void spawnInitialQuadrantRoots(
	GameContext &context,
	AsteroidRng &rng,
	CategoryDef &cat,
	std::vector<PlacedRock> &placed
) {
	constexpr float signs[4][2] = {
		{1.0f, 1.0f},
		{-1.0f, 1.0f},
		{1.0f, -1.0f},
		{-1.0f, -1.0f}
	};
	for (int q = 0; q < 4 && cat.budget > 0; ++q) {
		const float rootRad = rng.getFloat(cat.minSize, cat.maxSize);
		Vector3 rootPos = Vector3Zeros;
		if (!tryFindQuadrantRootPosition(rng, rootRad, signs[q][0], signs[q][1], placed, rootPos)) {
			continue;
		}
		spawnAndRecordRock(context, rootPos, rootRad, cat.sizeCategory, cat.modelPath, cat.damage, placed);
		cat.budget--;
	}
}

static void spawnRootCategoryClusters(
	GameContext &context,
	AsteroidRng &rng,
	CategoryDef &cat,
	std::vector<PlacedRock> &placed
) {
	if (placed.empty()) {
		spawnInitialQuadrantRoots(context, rng, cat, placed);
	}
	while (cat.budget > 0) {
		const float rootRad = rng.getFloat(cat.minSize, cat.maxSize);
		Vector3 rootPos = Vector3Zeros;
		if (!tryFindRootPosition(rng, rootRad, placed, rootPos)) {
			break;
		}
		spawnAndRecordRock(context, rootPos, rootRad, cat.sizeCategory, cat.modelPath, cat.damage, placed);
		cat.budget--;
		spreadRootSiblings(context, rng, cat, rootPos, rootRad, placed);
	}
}

static int pickRandomParentIndex(
	AsteroidRng &rng,
	const int requiredMinCategory,
	const std::vector<PlacedRock> &placed
) {
	std::vector<int> candidates;
	candidates.reserve(placed.size());
	for (size_t i = 0; i < placed.size(); ++i) {
		if (placed[i].sizeCategory > requiredMinCategory) {
			candidates.push_back(static_cast<int>(i));
		}
	}
	if (candidates.empty()) {
		return -1;
	}
	const int chosen = rng.getInt(0, static_cast<int>(candidates.size()) - 1);
	return candidates[static_cast<size_t>(chosen)];
}

static void spawnHierarchicalChildCategory(
	GameContext &context,
	AsteroidRng &rng,
	CategoryDef &cat,
	std::vector<PlacedRock> &placed
) {
	while (cat.budget > 0) {
		const float rad = rng.getFloat(cat.minSize, cat.maxSize);
		const int parentIdx = pickRandomParentIndex(rng, cat.sizeCategory, placed);
		Vector3 pos = Vector3Zeros;
		bool found = false;

		if (parentIdx >= 0) {
			const auto &parent = placed[static_cast<size_t>(parentIdx)];
			found = tryFindClusteredPosition(rng, parent.pos, parent.rad, rad, placed, pos);
		}
		if (!found) {
			found = tryFindRootPosition(rng, rad, placed, pos);
		}
		if (!found) {
			break;
		}
		spawnAndRecordRock(context, pos, rad, cat.sizeCategory, cat.modelPath, cat.damage, placed);
		cat.budget--;
	}
}

static std::vector<CategoryDef> loadStaticCategories(const GameContext &context) {
	std::vector<CategoryDef> categories;
	const auto sec = context.config.getSection("units.staticAsteroid");
	if (sec.is_object()) {
		for (const auto &[name, data] : sec.items()) {
			CategoryDef def;
			def.name = name;
			if (data.contains("sizeCategory") && data["sizeCategory"].is_number()) {
				def.sizeCategory = data["sizeCategory"].get<int>();
			}
			if (data.contains("minSize") && data["minSize"].is_number()) {
				def.minSize = data["minSize"].get<float>();
			}
			if (data.contains("maxSize") && data["maxSize"].is_number()) {
				def.maxSize = data["maxSize"].get<float>();
			}
			if (data.contains("budget") && data["budget"].is_number()) {
				def.budget = data["budget"].get<int>();
			}
			if (data.contains("modelPath") && data["modelPath"].is_string()) {
				def.modelPath = data["modelPath"].get<std::string>();
			}
			if (data.contains("damage") && data["damage"].is_number()) {
				def.damage = data["damage"].get<float>();
			}
			categories.push_back(def);
		}
	}
	if (categories.empty()) {
		categories = {
			{"bigRound", 3, 300.0f, 350.0f, 2, "assets/Models/asteroid/asteroid_big.obj", 50.0f},
			{"bigCavern", 3, 300.0f, 350.0f, 1, "assets/Models/asteroid/asteroid_cavern.obj", 50.0f},
			{"bigClaw", 3, 300.0f, 350.0f, 1, "assets/Models/asteroid/asteroid_claw.obj", 50.0f},
			{"medium", 2, 150.0f, 200.0f, 8, "assets/Models/asteroid/asteroid_faceted.obj", 50.0f},
			{"small", 1, 50.0f, 100.0f, 14, "assets/Models/asteroid/asteroid_faceted.obj", 40.0f}
		};
	}
	std::sort(categories.begin(), categories.end(), [](const CategoryDef &a, const CategoryDef &b) {
		return a.sizeCategory > b.sizeCategory;
	});
	return categories;
}

entt::entity spawnStaticAsteroid(
	GameContext &context,
	const Vector3 &pos,
	float rad,
	const std::string &modelPath,
	float damage
) {
	const float mass = computeAsteroidMass(rad);
	const entt::entity asteroid = spawnBaseAsteroid(
		context, rad, modelPath, damage, mass, 0.0f
	);
	context.registry.emplace<identity::tag::StaticObstacle>(asteroid);
	context.registry.emplace<physics::tag::Static>(asteroid);
	context.registry.emplace<physics::Position>(asteroid, pos);
	context.registry.emplace<lifetime::DisappearBound>(
		asteroid, getArenaSizeVec(context) * -1.0f, getArenaSizeVec(context)
	);
	return asteroid;
}

void spawnMapAsteroids(GameContext &context, uint32_t seed) {
	uint32_t resolvedSeed = seed;
	if (resolvedSeed == 0) {
		resolvedSeed = static_cast<uint32_t>(context.config.getInt("units.staticAsteroid.seed", 0));
	}
	AsteroidRng rng(resolvedSeed);

	auto categories = loadStaticCategories(context);
	std::vector<PlacedRock> placed;
	placed.reserve(40);

	for (auto &cat : categories) {
		if (cat.sizeCategory >= 2) {
			spawnRootCategoryClusters(context, rng, cat, placed);
			continue;
		}
		spawnHierarchicalChildCategory(context, rng, cat, placed);
	}
}
