#include "explosion_generator.hpp"
#include <cmath>
#include <numbers>
#include <vector>
#include <stdexcept>

namespace {

struct SphereInstance {
	gen_model::gen_types::Point3 center;
	float radius;
};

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

			const gen_model::gen_types::Point3 normal{
				sinPhi * cosTheta,
				cosPhi,
				sinPhi * sinTheta
			};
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
	spheres.reserve(9);
	spheres.push_back(SphereInstance{gen_model::gen_types::Point3{0.0f, 0.0f, 0.0f}, settings.coreRadius});

	const float d = settings.satelliteOffset / std::sqrt(3.0f);
	for (float sx : {-1.0f, 1.0f}) {
		for (float sy : {-1.0f, 1.0f}) {
			for (float sz : {-1.0f, 1.0f}) {
				spheres.push_back(SphereInstance{
					gen_model::gen_types::Point3{sx * d, sy * d, sz * d},
					settings.satelliteRadius
				});
			}
		}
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
	if (settings.coreRadius <= 0.0f || settings.satelliteRadius <= 0.0f) {
		throw std::invalid_argument("Explosion radii must be positive");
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
