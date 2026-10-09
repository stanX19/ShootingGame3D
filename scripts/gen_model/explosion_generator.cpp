#include "explosion_generator.hpp"
#include <cmath>
#include <numbers>
#include <vector>
#include <stdexcept>

namespace {

struct SphereInstance {
	gen_model::gen_types::Point3 center;
	float radius;
	float yaw = 0.0f;
	float pitch = 0.0f;
	float roll = 0.0f;
};

struct DeterministicRng {
	uint32_t state;
	explicit DeterministicRng(uint32_t seed) : state(seed ? seed : 123456789u) {}
	uint32_t next() {
		state = state * 1664525u + 1013904223u;
		return state;
	}
	float nextFloat(float minVal, float maxVal) {
		const float norm = static_cast<float>(next() & 0x00FFFFFFu) / static_cast<float>(0x01000000);
		return minVal + norm * (maxVal - minVal);
	}
};

gen_model::gen_types::Point3 randomUnitSphere(DeterministicRng &rng) {
	constexpr float pi = std::numbers::pi_v<float>;
	const float z = rng.nextFloat(-1.0f, 1.0f);
	const float phi = rng.nextFloat(0.0f, 2.0f * pi);
	const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
	return gen_model::gen_types::Point3{r * std::cos(phi), r * std::sin(phi), z};
}

inline gen_model::gen_types::Point3 rotatePoint(
	const gen_model::gen_types::Point3 &p,
	float yaw,
	float pitch,
	float roll
) {
	const float cy = std::cos(yaw), sy = std::sin(yaw);
	const float cp = std::cos(pitch), sp = std::sin(pitch);
	const float cr = std::cos(roll), sr = std::sin(roll);

	const float x1 = p.x, y1 = cp * p.y - sp * p.z, z1 = sp * p.y + cp * p.z;
	const float x2 = cy * x1 + sy * z1, y2 = y1, z2 = -sy * x1 + cy * z1;
	const float x3 = cr * x2 - sr * y2, y3 = sr * x2 + cr * y2, z3 = z2;
	return gen_model::gen_types::Point3{x3, y3, z3};
}

void appendSphereVertices(
	gen_model::gen_types::MeshData &mesh,
	const SphereInstance &sphere,
	int rings,
	int slices
) {
	constexpr float pi = std::numbers::pi_v<float>;

	for (int i = 0; i <= rings; ++i) {
		const float v = static_cast<float>(i) / static_cast<float>(rings);
		const float phi = v * pi;
		const float sinPhi = std::sin(phi);
		const float cosPhi = std::cos(phi);

		for (int j = 0; j <= slices; ++j) {
			const float u = static_cast<float>(j) / static_cast<float>(slices);
			const float theta = u * 2.0f * pi;
			const float sinTheta = std::sin(theta);
			const float cosTheta = std::cos(theta);

			const gen_model::gen_types::Point3 unrotatedNormal{
				sinPhi * cosTheta,
				cosPhi,
				sinPhi * sinTheta
			};
			const gen_model::gen_types::Point3 normal = rotatePoint(
				unrotatedNormal, sphere.yaw, sphere.pitch, sphere.roll
			);
			const gen_model::gen_types::Point3 pos{
				sphere.center.x + normal.x * sphere.radius,
				sphere.center.y + normal.y * sphere.radius,
				sphere.center.z + normal.z * sphere.radius
			};

			mesh.positions.push_back(pos);
			mesh.normals.push_back(normal);
			mesh.texcoords.push_back(gen_model::gen_types::Point2{u, v});
		}
	}
}

void appendSphereTriangles(
	gen_model::gen_types::MeshData &mesh,
	int baseVertexIndex,
	int rings,
	int slices
) {
	for (int i = 0; i < rings; ++i) {
		for (int j = 0; j < slices; ++j) {
			const int row1 = baseVertexIndex + i * (slices + 1);
			const int row2 = baseVertexIndex + (i + 1) * (slices + 1);
			const int p0 = row1 + j;
			const int p1 = row2 + j;
			const int p2 = row1 + (j + 1);
			const int p3 = row2 + (j + 1);

			mesh.triangles.push_back(gen_model::gen_types::Triangle{
				{p0, p1, p2}, {p0, p1, p2}, {p0, p1, p2}
			});
			mesh.triangles.push_back(gen_model::gen_types::Triangle{
				{p2, p1, p3}, {p2, p1, p3}, {p2, p1, p3}
			});
		}
	}
}

void appendSphere(
	gen_model::gen_types::MeshData &mesh,
	const SphereInstance &sphere,
	int rings,
	int slices
) {
	const int baseVertexIndex = static_cast<int>(mesh.positions.size());
	appendSphereVertices(mesh, sphere, rings, slices);
	appendSphereTriangles(mesh, baseVertexIndex, rings, slices);
}

std::vector<SphereInstance> buildSphereCluster(const gen_model::explosion::Settings &settings) {
	std::vector<SphereInstance> spheres;
	spheres.reserve(static_cast<size_t>(settings.subSphereCount + 1));
	spheres.push_back(SphereInstance{
		gen_model::gen_types::Point3{0.0f, 0.0f, 0.0f},
		settings.coreRadius,
		0.0f, 0.0f, 0.0f
	});

	DeterministicRng rng(settings.seed);
	int attempts = 0;
	while (static_cast<int>(spheres.size()) <= settings.subSphereCount && attempts < 1000) {
		attempts++;
		const gen_model::gen_types::Point3 dir = randomUnitSphere(rng);
		const float offset = rng.nextFloat(settings.minScatterOffset, settings.maxScatterOffset);
		const float subRad = rng.nextFloat(settings.minSubRadius, settings.maxSubRadius);
		const gen_model::gen_types::Point3 candidatePos{dir.x * offset, dir.y * offset, dir.z * offset};

		bool tooClose = false;
		for (size_t s = 1; s < spheres.size(); ++s) {
			const float dx = candidatePos.x - spheres[s].center.x;
			const float dy = candidatePos.y - spheres[s].center.y;
			const float dz = candidatePos.z - spheres[s].center.z;
			if (dx * dx + dy * dy + dz * dz < 0.04f) {
				tooClose = true;
				break;
			}
		}
		if (tooClose) {
			continue;
		}

		const float yaw = rng.nextFloat(0.1f, 3.1f);
		const float pitch = rng.nextFloat(0.1f, 3.1f);
		const float roll = rng.nextFloat(0.1f, 3.1f);

		spheres.push_back(SphereInstance{candidatePos, subRad, yaw, pitch, roll});
	}
	return spheres;
}

void normalizeMeshRadius(gen_model::gen_types::MeshData &mesh) {
	float maxDistSq = 0.000001f;
	for (const auto &p : mesh.positions) {
		const float distSq = p.x * p.x + p.y * p.y + p.z * p.z;
		if (distSq > maxDistSq) maxDistSq = distSq;
	}
	const float scale = 1.0f / std::sqrt(maxDistSq);
	for (auto &p : mesh.positions) {
		p = p * scale;
	}
}

} // namespace

gen_model::gen_types::AssetData gen_model::explosion::generate(const Settings &settings) {
	if (settings.rings < 3 || settings.slices < 3) {
		throw std::invalid_argument("Explosion rings and slices must be at least 3");
	}
	if (settings.coreRadius <= 0.0f || settings.minSubRadius <= 0.0f || settings.maxSubRadius < settings.minSubRadius) {
		throw std::invalid_argument("Explosion radii must be positive and maxSubRadius >= minSubRadius");
	}

	gen_types::AssetData asset;
	const auto spheres = buildSphereCluster(settings);
	for (const auto &s : spheres) {
		appendSphere(asset.mesh, s, settings.rings, settings.slices);
	}

	normalizeMeshRadius(asset.mesh);

	asset.texture.width = 1;
	asset.texture.height = 1;
	asset.texture.rgba = {255, 255, 255, 255};

	asset.normalMap.width = 1;
	asset.normalMap.height = 1;
	asset.normalMap.rgba = {128, 128, 255, 255};

	return asset;
}
