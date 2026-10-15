#include "asteroid_generator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace {
	constexpr float PI = 3.14159265358979323846f;

	std::uint32_t hashLattice(int x, int y, int z, std::uint32_t seed) {
		std::uint32_t value = seed;
		value ^= static_cast<std::uint32_t>(x) * 0x9E3779B1u;
		value ^= static_cast<std::uint32_t>(y) * 0x85EBCA77u;
		value ^= static_cast<std::uint32_t>(z) * 0xC2B2AE3Du;
		value ^= value >> 16;
		value *= 0x7FEB352Du;
		value ^= value >> 15;
		value *= 0x846CA68Bu;
		return value ^ (value >> 16);
	}

	float latticeValue(int x, int y, int z, std::uint32_t seed) {
		return static_cast<float>(hashLattice(x, y, z, seed)) / 4294967295.0f;
	}

	float smoothStep(float value) {
		return value * value * (3.0f - 2.0f * value);
	}

	float lerp(float left, float right, float amount) {
		return left + (right - left) * amount;
	}

	float valueNoise(gen_model::gen_types::Point3 point, std::uint32_t seed) {
		const int x0 = static_cast<int>(std::floor(point.x));
		const int y0 = static_cast<int>(std::floor(point.y));
		const int z0 = static_cast<int>(std::floor(point.z));
		const float tx = smoothStep(point.x - static_cast<float>(x0));
		const float ty = smoothStep(point.y - static_cast<float>(y0));
		const float tz = smoothStep(point.z - static_cast<float>(z0));

		const float x00 = lerp(latticeValue(x0, y0, z0, seed), latticeValue(x0 + 1, y0, z0, seed), tx);
		const float x10 = lerp(latticeValue(x0, y0 + 1, z0, seed), latticeValue(x0 + 1, y0 + 1, z0, seed), tx);
		const float x01 = lerp(latticeValue(x0, y0, z0 + 1, seed), latticeValue(x0 + 1, y0, z0 + 1, seed), tx);
		const float x11 = lerp(latticeValue(x0, y0 + 1, z0 + 1, seed), latticeValue(x0 + 1, y0 + 1, z0 + 1, seed), tx);
		return lerp(lerp(x00, x10, ty), lerp(x01, x11, ty), tz);
	}

	float fractalNoise(gen_model::gen_types::Point3 point, std::uint32_t seed) {
		float total = 0.0f;
		float amplitude = 0.5f;
		float frequency = 1.0f;
		float amplitudeTotal = 0.0f;
		for (int octave = 0; octave < 4; ++octave) {
			total += valueNoise(point * frequency, seed + static_cast<std::uint32_t>(octave) * 1013u) * amplitude;
			amplitudeTotal += amplitude;
			frequency *= 2.0f;
			amplitude *= 0.5f;
		}
		return total / amplitudeTotal;
	}

	void validate(const gen_model::asteroid::Settings& settings) {
		if (settings.shape == gen_model::asteroid::Shape::Ring) {
			if (settings.ringSegments < 3 || settings.ringSegments > 256) {
				throw std::invalid_argument("ringSegments must be between 3 and 256");
			}
			if (settings.tubeSegments < 3 || settings.tubeSegments > 128) {
				throw std::invalid_argument("tubeSegments must be between 3 and 128");
			}
		} else {
			if (settings.latitudeSegments < 3 || settings.latitudeSegments > 128) {
				throw std::invalid_argument("latitudeSegments must be between 3 and 128");
			}
			if (settings.longitudeSegments < 3 || settings.longitudeSegments > 256) {
				throw std::invalid_argument("longitudeSegments must be between 3 and 256");
			}
		}
		if (settings.minRadius <= 0.0f || settings.maxRadius < settings.minRadius) {
			throw std::invalid_argument("radius bounds must be positive and ordered");
		}
		if (settings.textureWidth < 2 || settings.textureWidth > 4096 || settings.textureHeight < 2 || settings.textureHeight > 2048) {
			throw std::invalid_argument("texture dimensions must be between 2 and 4096 wide and 2 and 2048 high");
		}
	}

	gen_model::gen_types::Point3 directionAt(float u, float v) {
		if (v <= 0.0f) {
			return {0.0f, 1.0f, 0.0f};
		}
		if (v >= 1.0f) {
			return {0.0f, -1.0f, 0.0f};
		}
		const float longitude = u * 2.0f * PI;
		const float latitude = (0.5f - v) * PI;
		const float cosLatitude = std::cos(latitude);
		return {
			cosLatitude * std::cos(longitude),
			std::sin(latitude),
			cosLatitude * std::sin(longitude)
		};
	}

        struct Crater {
                gen_model::gen_types::Point3 center;
                float cosineRadius;
                float depth;
                float rimHeight;
        };

        float hashUnit(int x, int y, int z, std::uint32_t seed) {
                return static_cast<float>(hashLattice(x, y, z, seed)) / 4294967295.0f;
        }

        std::vector<Crater> generateCraters(std::uint32_t seed, const gen_model::asteroid::CraterBandSettings& settings, int seedOffset) {
                std::vector<Crater> craters;
                craters.reserve(static_cast<std::size_t>(std::max(0, settings.count)));
                for (int index = 0; index < settings.count; ++index) {
                        const int sampleIndex = index + seedOffset;
                        const float y = hashUnit(sampleIndex, 0, 0, seed) * 2.0f - 1.0f;
                        const float longitude = hashUnit(sampleIndex, 1, 0, seed) * 2.0f * PI;
                        const float radial = std::sqrt(std::max(0.0f, 1.0f - y * y));
                        const float radius = settings.minRadius + (settings.maxRadius - settings.minRadius) * hashUnit(sampleIndex, 2, 0, seed);
                        craters.push_back({
                                {radial * std::cos(longitude), y, radial * std::sin(longitude)},
                                std::cos(radius),
                                settings.minDepth + hashUnit(sampleIndex, 3, 0, seed) * (settings.maxDepth - settings.minDepth),
                                settings.minRimHeight + hashUnit(sampleIndex, 4, 0, seed) * (settings.maxRimHeight - settings.minRimHeight)
                        });
                }
                return craters;
        }

        float craterHeight(gen_model::gen_types::Point3 direction, const std::vector<Crater>& craters) {
                float height = 0.0f;
                for (const Crater& crater : craters) {
                        const float cosineDistance = gen_model::gen_types::dot(direction, crater.center);
                        if (cosineDistance <= crater.cosineRadius)
                                continue;
                        const float distance = std::sqrt(std::clamp(
                                (1.0f - cosineDistance) / (1.0f - crater.cosineRadius),
                                0.0f,
                                1.0f
                        ));
                        const float bowlDistance = distance / 0.72f;
                        if (bowlDistance < 1.0f)
                                height -= crater.depth * (1.0f - smoothStep(bowlDistance));
                        const float rimDistance = std::abs(distance - 0.82f) / 0.18f;
                        if (rimDistance < 1.0f)
                                height += crater.rimHeight * (1.0f - smoothStep(rimDistance));
                }
                return height;
        }

        struct SurfaceFeatures {
                std::vector<Crater> macroCraters;
                std::vector<Crater> mediumCraters;
                std::vector<Crater> fineCraters;
        };

        SurfaceFeatures generateSurfaceFeatures(std::uint32_t seed, const gen_model::asteroid::Settings& settings) {
                return {
                        generateCraters(seed, settings.macroCraters, 0),
                        generateCraters(seed + 17u, settings.mediumCraters, 1000),
                        generateCraters(seed + 31u, settings.fineCraters, 2000)
                };
        }

        float surfaceHeight(gen_model::gen_types::Point3 direction, const gen_model::asteroid::Settings& settings, const SurfaceFeatures& features) {
                const float broadScale = settings.useMacroGeometry ? settings.macroFeatureFrequency : 3.0f;
                const float ridgeScale = settings.useMacroGeometry ? settings.mediumFeatureFrequency : 12.0f;
                const float grainScale = settings.useMacroGeometry ? settings.microFeatureFrequency : 48.0f;
                const float broadNoise = fractalNoise(direction * broadScale, settings.seed + 1543u);
                const float ridgedNoise = 1.0f - std::abs(fractalNoise(direction * ridgeScale, settings.seed + 7919u) * 2.0f - 1.0f);
                const float grainNoise = fractalNoise(direction * grainScale, settings.seed + 12347u);
                float height = broadNoise * settings.broadFeatureStrength
                        + (ridgedNoise - 0.5f) * settings.ridgeFeatureStrength
                        + (grainNoise - 0.5f) * settings.grainFeatureStrength
                        + craterHeight(direction, features.fineCraters);
                if (!settings.useMacroGeometry)
                        return height;
                return height
                        + craterHeight(direction, features.macroCraters) * 1.45f
                        + craterHeight(direction, features.mediumCraters) * 1.05f;
        }

	float macroSurfaceHeight(gen_model::gen_types::Point3 direction, const gen_model::asteroid::Settings& settings, const SurfaceFeatures& features) {
		const float broadNoise = fractalNoise(direction * settings.macroFeatureFrequency, settings.seed + 1543u);
		const float ridgeNoise = 1.0f - std::abs(fractalNoise(direction * settings.mediumFeatureFrequency, settings.seed + 7919u) * 2.0f - 1.0f);
		const float ravineNoise = 1.0f - std::abs(fractalNoise(direction * (settings.mediumFeatureFrequency * 2.0f), settings.seed + 23111u) * 2.0f - 1.0f);
		return broadNoise * 0.42f + (ridgeNoise - 0.5f) * 0.32f + (ravineNoise - 0.5f) * 0.14f
			+ craterHeight(direction, features.macroCraters) * 1.55f
			+ craterHeight(direction, features.mediumCraters) * 0.85f;
	}

	gen_model::gen_types::Point3 surfaceColor(gen_model::gen_types::Point3 direction, const gen_model::asteroid::Settings& settings, const SurfaceFeatures& features, float height) {
		if (!settings.useMacroGeometry)
			return {
				48.0f + height * 120.0f,
				43.0f + height * 100.0f,
				38.0f + height * 80.0f
			};

		const float broadColor = fractalNoise(direction * (settings.macroFeatureFrequency * 2.0f), settings.seed + 18431u);
		const float mediumColor = fractalNoise(direction * settings.mediumFeatureFrequency, settings.seed + 19333u);
		const float ravineColor = 1.0f - fractalNoise(direction * (settings.mediumFeatureFrequency * 1.5f), settings.seed + 20707u);
		const float macroRelief = craterHeight(direction, features.macroCraters);
		const float mediumRelief = craterHeight(direction, features.mediumCraters);
		const float macroBasin = std::clamp(-macroRelief * 8.0f, 0.0f, 1.0f);
		const float macroRim = std::clamp(macroRelief * 8.0f, 0.0f, 1.0f);
		const float mediumBasin = std::clamp(-mediumRelief * 12.0f, 0.0f, 1.0f);
		const float stonePatch = std::clamp((mediumColor - 0.35f) * 1.8f, 0.0f, 1.0f);
		const float ravine = std::clamp((ravineColor - 0.45f) * 1.8f, 0.0f, 1.0f);
		const auto blend = [](gen_model::gen_types::Point3 left, gen_model::gen_types::Point3 right, float amount) {
			return left * (1.0f - amount) + right * amount;
		};
		gen_model::gen_types::Point3 color = blend({26.0f, 31.0f, 36.0f}, {112.0f, 68.0f, 34.0f}, 0.18f + broadColor * 0.62f);
		color = blend(color, {108.0f, 101.0f, 83.0f}, mediumColor * 0.42f);
		color = blend(color, {150.0f, 82.0f, 38.0f}, macroRim * 0.65f);
		color = blend(color, {18.0f, 25.0f, 32.0f}, macroBasin * 0.75f);
		color = blend(color, {31.0f, 36.0f, 39.0f}, mediumBasin * 0.55f);
		color = blend(color, {16.0f, 22.0f, 28.0f}, ravine * 0.62f);
		return blend(color, {124.0f, 119.0f, 101.0f}, stonePatch * 0.35f);
	}

	std::uint8_t encodeNormalComponent(float value) {
		return static_cast<std::uint8_t>(std::clamp((value * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
	}

	void appendTriangle(gen_model::gen_types::MeshData& mesh, const std::vector<int>& normalOwners, std::array<int, 3> positions, std::array<int, 3> texcoords) {
		gen_model::gen_types::Point3 normal = gen_model::gen_types::cross(mesh.positions[positions[1]] - mesh.positions[positions[0]], mesh.positions[positions[2]] - mesh.positions[positions[0]]);
		const gen_model::gen_types::Point3 center = (mesh.positions[positions[0]] + mesh.positions[positions[1]] + mesh.positions[positions[2]]) * (1.0f / 3.0f);
		if (gen_model::gen_types::dot(normal, center) < 0.0f) {
			std::swap(positions[1], positions[2]);
			std::swap(texcoords[1], texcoords[2]);
			normal = normal * -1.0f;
		}
		for (const int positionIndex : positions) {
			const int normalOwner = normalOwners[static_cast<std::size_t>(positionIndex)];
			mesh.normals[static_cast<std::size_t>(normalOwner)] = mesh.normals[static_cast<std::size_t>(normalOwner)] + normal;
		}
		mesh.triangles.push_back(gen_model::gen_types::Triangle{
			positions,
			texcoords,
			{
				normalOwners[static_cast<std::size_t>(positions[0])],
				normalOwners[static_cast<std::size_t>(positions[1])],
				normalOwners[static_cast<std::size_t>(positions[2])]
			}
		});
	}

	void appendTriangleOriented(
		gen_model::gen_types::MeshData& mesh,
		const std::vector<int>& normalOwners,
		std::array<int, 3> positions,
		std::array<int, 3> texcoords
	) {
		const gen_model::gen_types::Point3 normal = gen_model::gen_types::cross(
			mesh.positions[positions[1]] - mesh.positions[positions[0]],
			mesh.positions[positions[2]] - mesh.positions[positions[0]]
		);
		for (const int positionIndex : positions) {
			const int normalOwner = normalOwners[static_cast<std::size_t>(positionIndex)];
			mesh.normals[static_cast<std::size_t>(normalOwner)] =
				mesh.normals[static_cast<std::size_t>(normalOwner)] + normal;
		}
		mesh.triangles.push_back(gen_model::gen_types::Triangle{
			positions,
			texcoords,
			{
				normalOwners[static_cast<std::size_t>(positions[0])],
				normalOwners[static_cast<std::size_t>(positions[1])],
				normalOwners[static_cast<std::size_t>(positions[2])]
			}
		});
	}

	struct SurfaceGrid {
		int rows = 0;
		int cols = 0;
		std::vector<gen_model::gen_types::Point3> positions;
		bool isTunnel = false;
	};

	struct CuttingPlane {
		gen_model::gen_types::Point3 normal;
		float distance;
	};

	static constexpr std::array<CuttingPlane, 13> FACETED_PLANES = {{
		{{-0.72f, 0.69f, 0.05f}, 0.62f},
		{{0.15f, 0.98f, 0.05f}, 0.82f},
		{{0.96f, -0.15f, 0.05f}, 0.75f},
		{{-0.18f, -0.96f, 0.05f}, 0.80f},
		{{-0.96f, -0.12f, 0.05f}, 0.68f},
		{{0.05f, 0.10f, 0.98f}, 0.38f},
		{{-0.05f, -0.10f, -0.98f}, 0.38f},
		{{0.55f, 0.55f, 0.60f}, 0.65f},
		{{-0.55f, 0.55f, 0.60f}, 0.60f},
		{{0.55f, -0.55f, -0.60f}, 0.62f},
		{{-0.55f, -0.55f, -0.60f}, 0.60f},
		{{0.10f, 0.70f, 0.70f}, 0.52f},
		{{-0.10f, -0.70f, 0.70f}, 0.52f}
	}};

	static constexpr std::array<float, 24> CAVERN_OUTER_PROFILE = {
		0.88f, 0.90f, 0.93f, 0.95f, 0.90f, 0.85f,
		0.83f, 0.84f, 0.88f, 0.92f, 0.87f, 0.85f,
		0.84f, 0.82f, 0.80f, 0.78f, 0.76f, 0.75f,
		0.75f, 0.77f, 0.80f, 0.83f, 0.86f, 0.87f
	};

	static constexpr std::array<gen_model::gen_types::Point2, 24> CLAW_PROFILE = {{
		{-0.82f, 0.44f}, {-0.70f, 0.40f}, {-0.50f, 0.36f}, {-0.26f, 0.28f},
		{-0.02f, 0.16f}, {0.24f, 0.02f}, {0.38f, -0.14f}, {0.34f, -0.32f},
		{0.12f, -0.40f}, {-0.15f, -0.38f}, {-0.42f, -0.22f}, {-0.58f, -0.12f},
		{-0.72f, -0.22f}, {-0.58f, -0.52f}, {-0.30f, -0.72f}, {0.04f, -0.80f},
		{0.38f, -0.72f}, {0.60f, -0.52f}, {0.72f, -0.22f}, {0.75f, 0.08f},
		{0.68f, 0.34f}, {0.45f, 0.45f}, {0.05f, 0.50f}, {-0.45f, 0.48f}
	}};

	static constexpr std::array<std::array<int, 3>, 24> CLAW_CAP_TRIANGLES = {{
		{23, 0, 1}, {23, 1, 2}, {23, 2, 3}, {23, 3, 4}, {23, 4, 5},
		{10, 11, 12}, {9, 10, 12}, {9, 12, 13}, {8, 9, 13}, {8, 13, 14},
		{7, 8, 14}, {7, 14, 15}, {7, 15, 16}, {6, 7, 16}, {6, 16, 17},
		{6, 17, 18}, {5, 6, 18}, {23, 5, 18}, {23, 18, 24}, {18, 19, 24},
		{19, 23, 24}, {23, 19, 20}, {23, 20, 21}, {21, 22, 23}
	}};

	float length(const gen_model::gen_types::Point3& p) {
		return std::sqrt(gen_model::gen_types::dot(p, p));
	}

	void generateFacetedGeometry(
		gen_model::gen_types::MeshData& mesh,
		const gen_model::asteroid::Settings& settings,
		SurfaceGrid& grid
	) {
		const int lats = 16;
		const int lons = 24;
		const int rowWidth = lons + 1;
		grid.rows = lats + 1;
		grid.cols = lons + 1;
		grid.positions.resize(static_cast<std::size_t>(grid.rows * grid.cols));
		grid.isTunnel = false;

		std::vector<CuttingPlane> normalizedPlanes;
		normalizedPlanes.reserve(FACETED_PLANES.size());
		for (const auto& plane : FACETED_PLANES) {
			normalizedPlanes.push_back({gen_model::gen_types::normalize(plane.normal), plane.distance});
		}

		float maxRadius = 0.0f;
		for (int row = 0; row <= lats; ++row) {
			const float v = static_cast<float>(row) / static_cast<float>(lats);
			const float lat = (0.5f - v) * PI;
			const float cosLat = std::cos(lat);
			const float sinLat = std::sin(lat);
			for (int col = 0; col <= lons; ++col) {
				const float u = static_cast<float>(col) / static_cast<float>(lons);
				const float lon = u * 2.0f * PI;
				const gen_model::gen_types::Point3 dir{cosLat * std::cos(lon), sinLat, cosLat * std::sin(lon)};
				float r = 10.0f;
				for (const auto& plane : normalizedPlanes) {
					const float d = gen_model::gen_types::dot(plane.normal, dir);
					if (d > 0.0001f) {
						r = std::min(r, plane.distance / d);
					}
				}
				const gen_model::gen_types::Point3 pos = dir * r;
				maxRadius = std::max(maxRadius, length(pos));
				grid.positions[static_cast<std::size_t>(row * grid.cols + col)] = pos;
			}
		}

		const float scale = maxRadius > 0.0001f ? settings.maxRadius / maxRadius : 1.0f;
		for (auto& p : grid.positions) {
			p = p * scale;
		}

		std::vector<gen_model::gen_types::Point2> uvGrid(static_cast<std::size_t>(grid.rows * grid.cols));
		for (int row = 0; row <= lats; ++row) {
			const float v = static_cast<float>(row) / static_cast<float>(lats);
			for (int col = 0; col <= lons; ++col) {
				const float u = static_cast<float>(col) / static_cast<float>(lons);
				uvGrid[static_cast<std::size_t>(row * grid.cols + col)] = {u, v};
			}
		}

		mesh.positions.reserve(grid.positions.size());
		mesh.texcoords.reserve(uvGrid.size());
		mesh.normals.assign(grid.positions.size(), {0.0f, 0.0f, 0.0f});
		mesh.triangles.reserve(static_cast<std::size_t>(lats * lons * 2));

		for (std::size_t i = 0; i < grid.positions.size(); ++i) {
			mesh.positions.push_back(grid.positions[i]);
			mesh.texcoords.push_back(uvGrid[i]);
		}

		std::vector<int> normalOwners(mesh.positions.size());
		for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
			normalOwners[i] = static_cast<int>(i);
		}
		for (int row = 0; row <= lats; ++row) {
			normalOwners[static_cast<std::size_t>(row * rowWidth + lons)] = row * rowWidth;
		}

		for (int row = 0; row < lats; ++row) {
			for (int col = 0; col < lons; ++col) {
				const int a = row * rowWidth + col;
				const int b = a + 1;
				const int d = (row + 1) * rowWidth + col;
				const int c = d + 1;
				if (row == 0) {
					appendTriangleOriented(mesh, normalOwners, {a, c, d}, {a, c, d});
					continue;
				}
				if (row == lats - 1) {
					appendTriangleOriented(mesh, normalOwners, {a, b, d}, {a, b, d});
					continue;
				}
				appendTriangleOriented(mesh, normalOwners, {a, b, c}, {a, b, c});
				appendTriangleOriented(mesh, normalOwners, {a, c, d}, {a, c, d});
			}
		}

		for (std::size_t index = 0; index < mesh.normals.size(); ++index) {
			if (normalOwners[index] == static_cast<int>(index)) {
				mesh.normals[index] = gen_model::gen_types::normalize(mesh.normals[index]);
			}
		}
		for (std::size_t index = 0; index < mesh.normals.size(); ++index) {
			mesh.normals[index] = mesh.normals[static_cast<std::size_t>(normalOwners[index])];
		}
	}

	void generateCavernGeometry(
		gen_model::gen_types::MeshData& mesh,
		const gen_model::asteroid::Settings& settings,
		SurfaceGrid& grid
	) {
		const int rSegs = 24;
		const int tSegs = 16;
		grid.rows = rSegs + 1;
		grid.cols = tSegs + 1;
		grid.positions.resize(static_cast<std::size_t>(grid.rows * grid.cols));
		grid.isTunnel = true;

		constexpr float rChamber = 0.55f;
		constexpr float rSmallHole = 0.14f;

		float maxRadius = 0.0f;
		for (int r = 0; r <= rSegs; ++r) {
			const float angle = (static_cast<float>(r) / static_cast<float>(rSegs)) * 2.0f * PI;
			const float sinA = std::sin(angle);
			const float cosA = std::cos(angle);

			// 3D Fractal Noise for organic, asymmetric boulder hull (radius 0.70 to 1.10)
			const float broad = fractalNoise({sinA * 1.2f, cosA * 1.2f, 0.2f}, settings.seed + 1543u);
			const float lobe = fractalNoise({-cosA * 0.7f, sinA * 0.7f, -0.4f}, settings.seed + 4099u);
			const float ridge = 1.0f - std::abs(fractalNoise({sinA * 2.8f, cosA * 2.8f, 0.0f}, settings.seed + 7919u) * 2.0f - 1.0f);
			const float rOut = 0.75f + broad * 0.28f + (lobe - 0.5f) * 0.18f + (ridge - 0.5f) * 0.10f;

			// Asymmetric vertical boulder scale (Z ~0.70 to 0.95, completely non-planar)
			const float topNoise = fractalNoise({cosA * 1.0f, sinA * 1.0f, 0.8f}, settings.seed + 2027u);
			const float botNoise = fractalNoise({-sinA * 1.0f, cosA * 1.0f, -0.8f}, settings.seed + 5381u);
			const float zTop = 0.72f + topNoise * 0.22f;
			const float zBot = 0.70f + botNoise * 0.22f;

			// Natural arched cave mouths for East (r=5,6,7) and West (r=17,18,19) portals
			const bool isArchCenter = (r % rSegs == 6) || (r % rSegs == 18);
			const float archArchZ = isArchCenter ? 0.12f : 0.0f;
			const float archDipFloorZ = isArchCenter ? -0.08f : 0.0f;

			for (int t = 0; t <= tSegs; ++t) {
				float currR = 0.0f;
				float currZ = 0.0f;
				if (t <= 4) {
					// Spacious central camping chamber with smooth belly bulge
					const float frac = static_cast<float>(t) / 4.0f;
					currZ = -zBot + frac * (zTop + zBot);
					const float belly = 4.0f * frac * (1.0f - frac);
					currR = rSmallHole + belly * (rChamber - rSmallHole);
					if (t == 3) {
						currZ += archArchZ;
					} else if (t == 1) {
						currZ += archDipFloorZ;
					}
				} else if (t <= 8) {
					// Top boulder dome (spherical rock crown, curves UP strongly)
					const float frac = static_cast<float>(t - 4) / 4.0f;
					currR = rSmallHole + frac * (rOut - rSmallHole);
					const float domeArc = std::sin(frac * PI) * 0.28f;
					currZ = zTop + domeArc - frac * 0.15f;
				} else if (t <= 12) {
					// Outer cliff flank (curved boulder waist with spherical arc)
					const float frac = static_cast<float>(t - 8) / 4.0f;
					currZ = (zTop - 0.15f) * (1.0f - frac) - (zBot - 0.15f) * frac;
					const float waistBulge = std::sin(frac * PI) * 0.18f;
					currR = rOut + waistBulge;
					if (t == 9) {
						currZ += archArchZ;
					} else if (t == 11) {
						currZ += archDipFloorZ;
					}
				} else {
					// Bottom boulder dome (spherical rock base, curves DOWN strongly)
					const float frac = static_cast<float>(t - 12) / 4.0f;
					currR = rOut - frac * (rOut - rSmallHole);
					const float domeArc = std::sin(frac * PI) * 0.26f;
					currZ = -zBot - domeArc;
				}

				float x = currR * sinA;
				float y = currR * cosA;
				float z = currZ;

				// 3D craggy displacement on outer hull and rims
				if (t >= 4 && t < 16) {
					const gen_model::gen_types::Point3 pNorm = gen_model::gen_types::normalize({x, y, z});
					const float cragM = (fractalNoise(pNorm * 1.8f, settings.seed + 888u) - 0.5f) * 0.20f;
					const float cragF = (fractalNoise(pNorm * 4.5f, settings.seed + 9999u) - 0.5f) * 0.08f;
					const float totCrag = cragM + cragF;
					x += pNorm.x * totCrag;
					y += pNorm.y * totCrag;
					z += pNorm.z * totCrag;
				}

				const gen_model::gen_types::Point3 pos{x, y, z};
				maxRadius = std::max(maxRadius, length(pos));
				grid.positions[static_cast<std::size_t>(r * grid.cols + t)] = pos;
			}
		}

		const float scale = maxRadius > 0.0001f ? settings.maxRadius / maxRadius : 1.0f;
		for (auto& p : grid.positions) {
			p = p * scale;
		}

		std::vector<gen_model::gen_types::Point2> uvGrid(static_cast<std::size_t>(grid.rows * grid.cols));
		for (int t = 0; t <= tSegs; ++t) {
			float cum = 0.0f;
			for (int r = 1; r <= rSegs; ++r) {
				const std::size_t cur = static_cast<std::size_t>(r * grid.cols + t);
				const std::size_t prev = static_cast<std::size_t>((r - 1) * grid.cols + t);
				cum += length(grid.positions[cur] - grid.positions[prev]);
				uvGrid[cur].x = cum;
			}
			const std::size_t last = static_cast<std::size_t>(rSegs * grid.cols + t);
			const float total = uvGrid[last].x;
			if (total > 0.0001f) {
				for (int r = 0; r <= rSegs; ++r) {
					uvGrid[static_cast<std::size_t>(r * grid.cols + t)].x /= total;
				}
			}
		}

		for (int r = 0; r <= rSegs; ++r) {
			float cum = 0.0f;
			for (int t = 1; t <= tSegs; ++t) {
				const std::size_t cur = static_cast<std::size_t>(r * grid.cols + t);
				const std::size_t prev = static_cast<std::size_t>(r * grid.cols + t - 1);
				cum += length(grid.positions[cur] - grid.positions[prev]);
				uvGrid[cur].y = cum;
			}
			const std::size_t last = static_cast<std::size_t>(r * grid.cols + tSegs);
			const float total = uvGrid[last].y;
			if (total > 0.0001f) {
				for (int t = 0; t <= tSegs; ++t) {
					uvGrid[static_cast<std::size_t>(r * grid.cols + t)].y /= total;
				}
			}
		}

		mesh.positions.reserve(grid.positions.size());
		mesh.texcoords.reserve(uvGrid.size());
		mesh.normals.assign(grid.positions.size(), {0.0f, 0.0f, 0.0f});
		mesh.triangles.reserve(static_cast<std::size_t>(rSegs * tSegs * 2));

		for (std::size_t i = 0; i < grid.positions.size(); ++i) {
			mesh.positions.push_back(grid.positions[i]);
			mesh.texcoords.push_back(uvGrid[i]);
		}

		std::vector<int> normalOwners(mesh.positions.size());
		for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
			normalOwners[i] = static_cast<int>(i);
		}
		for (int t = 0; t <= tSegs; ++t) {
			normalOwners[static_cast<std::size_t>(rSegs * grid.cols + t)] = t;
		}

		const auto isPortalHole = [](int r, int t) {
			if ((r == 5 || r == 6) && (t == 1 || t == 2 || t == 9 || t == 10)) {
				return true;
			}
			if ((r == 17 || r == 18) && (t == 1 || t == 2 || t == 9 || t == 10)) {
				return true;
			}
			return false;
		};

		const auto getIdx = [gridCols = grid.cols](int r, int t) {
			return r * gridCols + t;
		};

		for (int r = 0; r < rSegs; ++r) {
			for (int t = 0; t < tSegs; ++t) {
				if (isPortalHole(r, t)) {
					continue;
				}
				const int p00 = getIdx(r, t);
				const int p10 = getIdx(r + 1, t);
				const int p11 = getIdx(r + 1, t + 1);
				const int p01 = getIdx(r, t + 1);
				appendTriangleOriented(mesh, normalOwners, {p00, p10, p01}, {p00, p10, p01});
				appendTriangleOriented(mesh, normalOwners, {p01, p10, p11}, {p01, p10, p11});
			}
		}

		const auto addPortalSleeve = [&](int rStart, int rEnd) {
			// Ceiling: connect inner t=3 to outer t=9 (faces DOWN into tunnel)
			for (int r = rStart; r < rEnd; ++r) {
				const int i3 = getIdx(r, 3);
				const int i9 = getIdx(r, 9);
				const int next3 = getIdx(r + 1, 3);
				const int next9 = getIdx(r + 1, 9);
				appendTriangleOriented(mesh, normalOwners, {i3, i9, next3}, {i3, i9, next3});
				appendTriangleOriented(mesh, normalOwners, {next3, i9, next9}, {next3, i9, next9});
			}

			// Floor: connect inner t=1 to outer t=11 (faces UP into tunnel)
			for (int r = rStart; r < rEnd; ++r) {
				const int i1 = getIdx(r, 1);
				const int i11 = getIdx(r, 11);
				const int next1 = getIdx(r + 1, 1);
				const int next11 = getIdx(r + 1, 11);
				appendTriangleOriented(mesh, normalOwners, {i1, next1, i11}, {i1, next1, i11});
				appendTriangleOriented(mesh, normalOwners, {next1, next11, i11}, {next1, next11, i11});
			}

			// Left jamb at rStart: faces into tunnel
			const int l1 = getIdx(rStart, 1);
			const int l2 = getIdx(rStart, 2);
			const int l3 = getIdx(rStart, 3);
			const int l9 = getIdx(rStart, 9);
			const int l10 = getIdx(rStart, 10);
			const int l11 = getIdx(rStart, 11);
			appendTriangleOriented(mesh, normalOwners, {l1, l11, l2}, {l1, l11, l2});
			appendTriangleOriented(mesh, normalOwners, {l2, l11, l10}, {l2, l11, l10});
			appendTriangleOriented(mesh, normalOwners, {l2, l10, l3}, {l2, l10, l3});
			appendTriangleOriented(mesh, normalOwners, {l3, l10, l9}, {l3, l10, l9});

			// Right jamb at rEnd: faces into tunnel
			const int e1 = getIdx(rEnd, 1);
			const int e2 = getIdx(rEnd, 2);
			const int e3 = getIdx(rEnd, 3);
			const int e9 = getIdx(rEnd, 9);
			const int e10 = getIdx(rEnd, 10);
			const int e11 = getIdx(rEnd, 11);
			appendTriangleOriented(mesh, normalOwners, {e1, e2, e11}, {e1, e2, e11});
			appendTriangleOriented(mesh, normalOwners, {e2, e10, e11}, {e2, e10, e11});
			appendTriangleOriented(mesh, normalOwners, {e2, e3, e10}, {e2, e3, e10});
			appendTriangleOriented(mesh, normalOwners, {e3, e9, e10}, {e3, e9, e10});
		};

		addPortalSleeve(5, 7);
		addPortalSleeve(17, 19);

		for (std::size_t index = 0; index < mesh.normals.size(); ++index) {
			if (normalOwners[index] == static_cast<int>(index)) {
				mesh.normals[index] = gen_model::gen_types::normalize(mesh.normals[index]);
			}
		}
		for (std::size_t index = 0; index < mesh.normals.size(); ++index) {
			mesh.normals[index] = mesh.normals[static_cast<std::size_t>(normalOwners[index])];
		}
	}

	void generateClawGeometry(
		gen_model::gen_types::MeshData& mesh,
		const gen_model::asteroid::Settings& settings,
		SurfaceGrid& grid
	) {
		const int numPts = 24;
		const int numSlices = 14;
		grid.rows = numSlices + 1;
		grid.cols = numPts + 1;
		grid.positions.resize(static_cast<std::size_t>(grid.rows * grid.cols));
		grid.isTunnel = false;

		float maxRadius = 0.0f;
		for (int s = 0; s <= numSlices; ++s) {
			const float vFrac = static_cast<float>(s) / static_cast<float>(numSlices);
			const float z = (vFrac - 0.5f) * 0.76f;
			const float normV = (vFrac - 0.5f) * 2.0f;
			const float taper = std::sqrt(std::max(0.05f, 1.0f - 0.85f * (normV * normV))) * 0.65f + 0.35f;
			const float cragFade = std::max(0.0f, 1.0f - normV * normV);

			for (int i = 0; i <= numPts; ++i) {
				const auto& pt = CLAW_PROFILE[static_cast<std::size_t>(i % numPts)];
				float x = pt.x * taper;
				float y = pt.y * taper;
				const float crag = 0.015f * std::sin(x * 10.0f + y * 13.0f + z * 8.0f) * cragFade;
				x += crag;
				y += crag;
				const gen_model::gen_types::Point3 pos{x, y, z};
				maxRadius = std::max(maxRadius, length(pos));
				grid.positions[static_cast<std::size_t>(s * grid.cols + i)] = pos;
			}
		}

		constexpr float centroidX = 0.34f;
		constexpr float centroidY = 0.11333333f;
		const float capTaper = std::sqrt(std::max(0.05f, 1.0f - 0.85f)) * 0.65f + 0.35f;
		const gen_model::gen_types::Point3 frontCentroid{centroidX * capTaper, centroidY * capTaper, grid.positions[0].z};
		const gen_model::gen_types::Point3 backCentroid{centroidX * capTaper, centroidY * capTaper, grid.positions[static_cast<std::size_t>(numSlices * grid.cols)].z};

		maxRadius = std::max(maxRadius, length(frontCentroid));
		maxRadius = std::max(maxRadius, length(backCentroid));

		const float scale = maxRadius > 0.0001f ? settings.maxRadius / maxRadius : 1.0f;
		for (auto& p : grid.positions) {
			p = p * scale;
		}
		const gen_model::gen_types::Point3 scaledFrontCentroid = frontCentroid * scale;
		const gen_model::gen_types::Point3 scaledBackCentroid = backCentroid * scale;

		std::vector<gen_model::gen_types::Point2> uvGrid(static_cast<std::size_t>(grid.rows * grid.cols));
		for (int s = 0; s <= numSlices; ++s) {
			float cum = 0.0f;
			for (int i = 1; i <= numPts; ++i) {
				const std::size_t cur = static_cast<std::size_t>(s * grid.cols + i);
				const std::size_t prev = static_cast<std::size_t>(s * grid.cols + i - 1);
				cum += length(grid.positions[cur] - grid.positions[prev]);
				uvGrid[cur].x = cum;
			}
			const std::size_t last = static_cast<std::size_t>(s * grid.cols + numPts);
			const float total = uvGrid[last].x;
			if (total > 0.0001f) {
				for (int i = 0; i <= numPts; ++i) {
					uvGrid[static_cast<std::size_t>(s * grid.cols + i)].x /= total;
				}
			}
		}

		for (int i = 0; i <= numPts; ++i) {
			float cum = 0.0f;
			for (int s = 1; s <= numSlices; ++s) {
				const std::size_t cur = static_cast<std::size_t>(s * grid.cols + i);
				const std::size_t prev = static_cast<std::size_t>((s - 1) * grid.cols + i);
				cum += length(grid.positions[cur] - grid.positions[prev]);
				uvGrid[cur].y = cum;
			}
			const std::size_t last = static_cast<std::size_t>(numSlices * grid.cols + i);
			const float total = uvGrid[last].y;
			if (total > 0.0001f) {
				for (int s = 0; s <= numSlices; ++s) {
					uvGrid[static_cast<std::size_t>(s * grid.cols + i)].y /= total;
				}
			}
		}

		mesh.positions.reserve(grid.positions.size() + 2);
		mesh.texcoords.reserve(grid.positions.size() + 2);
		mesh.triangles.reserve(static_cast<std::size_t>(numSlices * numPts * 2 + 48));

		for (std::size_t idx = 0; idx < grid.positions.size(); ++idx) {
			mesh.positions.push_back(grid.positions[idx]);
			mesh.texcoords.push_back(uvGrid[idx]);
		}

		const int idxFrontCentroid = static_cast<int>(mesh.positions.size());
		mesh.positions.push_back(scaledFrontCentroid);
		mesh.texcoords.push_back({scaledFrontCentroid.x * 0.5f + 0.5f, scaledFrontCentroid.y * 0.5f + 0.5f});

		const int idxBackCentroid = static_cast<int>(mesh.positions.size());
		mesh.positions.push_back(scaledBackCentroid);
		mesh.texcoords.push_back({scaledBackCentroid.x * 0.5f + 0.5f, scaledBackCentroid.y * 0.5f + 0.5f});

		mesh.normals.assign(mesh.positions.size(), {0.0f, 0.0f, 0.0f});
		std::vector<int> normalOwners(mesh.positions.size());
		for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
			normalOwners[i] = static_cast<int>(i);
		}

		const int rowStride = grid.cols;
		for (int s = 0; s < numSlices; ++s) {
			for (int i = 0; i < numPts; ++i) {
				const int p00 = s * rowStride + i;
				const int p10 = (s + 1) * rowStride + i;
				const int p11 = (s + 1) * rowStride + (i + 1);
				const int p01 = s * rowStride + (i + 1);
				appendTriangleOriented(mesh, normalOwners, {p00, p01, p10}, {p00, p01, p10});
				appendTriangleOriented(mesh, normalOwners, {p01, p11, p10}, {p01, p11, p10});
			}
		}

		// Dedicated planar UVs for claw caps to eliminate seam-crossing streaks
		const int capUvBase = static_cast<int>(mesh.texcoords.size());
		for (const auto& p : mesh.positions) {
			mesh.texcoords.push_back({p.x * 0.45f + 0.5f, p.y * 0.45f + 0.5f});
		}

		for (const auto& tri : CLAW_CAP_TRIANGLES) {
			const int v0 = tri[0] == 24 ? idxFrontCentroid : tri[0];
			const int v1 = tri[1] == 24 ? idxFrontCentroid : tri[1];
			const int v2 = tri[2] == 24 ? idxFrontCentroid : tri[2];
			appendTriangleOriented(mesh, normalOwners, {v0, v2, v1}, {capUvBase + v0, capUvBase + v2, capUvBase + v1});
		}

		const int baseRear = numSlices * rowStride;
		for (const auto& tri : CLAW_CAP_TRIANGLES) {
			const int v0 = tri[0] == 24 ? idxBackCentroid : baseRear + tri[0];
			const int v1 = tri[1] == 24 ? idxBackCentroid : baseRear + tri[1];
			const int v2 = tri[2] == 24 ? idxBackCentroid : baseRear + tri[2];
			appendTriangleOriented(mesh, normalOwners, {v0, v1, v2}, {capUvBase + v0, capUvBase + v1, capUvBase + v2});
		}

		for (std::size_t index = 0; index < mesh.normals.size(); ++index) {
			mesh.normals[index] = gen_model::gen_types::normalize(mesh.normals[index]);
		}
	}

	void generateSphericalGeometry(
		gen_model::gen_types::MeshData& mesh,
		const gen_model::asteroid::Settings& settings,
		const SurfaceFeatures& features
	) {
		const int rowWidth = settings.longitudeSegments + 1;
		mesh.positions.reserve(static_cast<std::size_t>((settings.latitudeSegments + 1) * rowWidth));
		mesh.texcoords.reserve(mesh.positions.capacity());
		mesh.normals.reserve(mesh.positions.capacity());
		mesh.triangles.reserve(static_cast<std::size_t>(settings.longitudeSegments * (settings.latitudeSegments * 2 - 2)));

		std::vector<float> radialSamples;
		radialSamples.reserve(mesh.positions.capacity());
		float minimumSample = 1.0f;
		float maximumSample = 0.0f;
		for (int row = 0; row <= settings.latitudeSegments; ++row) {
			const float v = static_cast<float>(row) / static_cast<float>(settings.latitudeSegments);
			for (int column = 0; column <= settings.longitudeSegments; ++column) {
				const float u = static_cast<float>(column) / static_cast<float>(settings.longitudeSegments);
				const gen_model::gen_types::Point3 direction = directionAt(u, v);
				const float sample = settings.useMacroGeometry
					? macroSurfaceHeight(direction, settings, features)
					: fractalNoise(direction * 3.0f, settings.seed);
				radialSamples.push_back(sample);
				minimumSample = std::min(minimumSample, sample);
				maximumSample = std::max(maximumSample, sample);
				mesh.texcoords.push_back({u, v});
			}
		}
		const float sampleRange = maximumSample - minimumSample;
		for (std::size_t index = 0; index < radialSamples.size(); ++index) {
			const float normalizedSample = sampleRange > 0.0f
				? (radialSamples[index] - minimumSample) / sampleRange
				: 0.5f;
			const float radius = settings.minRadius + (settings.maxRadius - settings.minRadius) * normalizedSample;
			const int row = static_cast<int>(index) / rowWidth;
			const int column = static_cast<int>(index) % rowWidth;
			const float u = static_cast<float>(column) / static_cast<float>(settings.longitudeSegments);
			const float v = static_cast<float>(row) / static_cast<float>(settings.latitudeSegments);
			const gen_model::gen_types::Point3 dir = directionAt(u, v);
			mesh.positions.push_back(dir * radius);
		}

		std::vector<int> normalOwners(mesh.positions.size());
		mesh.normals.assign(mesh.positions.size(), {0.0f, 0.0f, 0.0f});
		for (int row = 0; row <= settings.latitudeSegments; ++row) {
			for (int column = 0; column <= settings.longitudeSegments; ++column) {
				const int canonicalColumn = column == settings.longitudeSegments ? 0 : column;
				const int canonicalColumnIndex = row * rowWidth + canonicalColumn;
				const int positionIndex = row * rowWidth + column;
				normalOwners[static_cast<std::size_t>(positionIndex)] = canonicalColumnIndex;
			}
		}
		for (int column = 1; column <= settings.longitudeSegments; ++column) {
			normalOwners[static_cast<std::size_t>(column)] = 0;
			const int southPole = settings.latitudeSegments * rowWidth;
			normalOwners[static_cast<std::size_t>(southPole + column)] = southPole;
		}

		for (int row = 0; row < settings.latitudeSegments; ++row) {
			for (int column = 0; column < settings.longitudeSegments; ++column) {
				const int a = row * rowWidth + column;
				const int b = a + 1;
				const int d = (row + 1) * rowWidth + column;
				const int c = d + 1;
				if (row == 0) {
					appendTriangle(mesh, normalOwners, {a, d, c}, {a, d, c});
					continue;
				}
				if (row == settings.latitudeSegments - 1) {
					appendTriangle(mesh, normalOwners, {a, b, d}, {a, b, d});
					continue;
				}
				appendTriangle(mesh, normalOwners, {a, b, c}, {a, b, c});
				appendTriangle(mesh, normalOwners, {a, c, d}, {a, c, d});
			}
		}
		for (std::size_t index = 0; index < mesh.normals.size(); ++index) {
			if (normalOwners[index] == static_cast<int>(index)) {
				mesh.normals[index] = gen_model::gen_types::normalize(mesh.normals[index]);
			}
		}
		for (std::size_t index = 0; index < mesh.normals.size(); ++index) {
			mesh.normals[index] = mesh.normals[static_cast<std::size_t>(normalOwners[index])];
		}
	}

	void generateProceduralTextures(
		gen_model::gen_types::AssetData& asset,
		const gen_model::asteroid::Settings& settings,
		const SurfaceGrid& grid,
		const SurfaceFeatures& features
	) {
		const std::size_t texelCount = static_cast<std::size_t>(settings.textureWidth * settings.textureHeight);
		std::vector<float> heights(texelCount);
		asset.texture.width = settings.textureWidth;
		asset.texture.height = settings.textureHeight;
		asset.texture.rgba.resize(texelCount * 4);

		for (int row = 0; row < settings.textureHeight; ++row) {
			const float v = static_cast<float>(row) / static_cast<float>(settings.textureHeight - 1);
			for (int col = 0; col < settings.textureWidth; ++col) {
				const float u = static_cast<float>(col) / static_cast<float>(settings.textureWidth - 1);

				const float rIdx = (grid.isTunnel ? u : v) * static_cast<float>(grid.rows - 1);
				const float cIdx = (grid.isTunnel ? v : u) * static_cast<float>(grid.cols - 1);

				const int r0 = std::clamp(static_cast<int>(std::floor(rIdx)), 0, grid.rows - 2);
				const int r1 = r0 + 1;
				const float fr = rIdx - static_cast<float>(r0);

				const int c0 = std::clamp(static_cast<int>(std::floor(cIdx)), 0, grid.cols - 2);
				const int c1 = c0 + 1;
				const float fc = cIdx - static_cast<float>(c0);

				const auto& p00 = grid.positions[static_cast<std::size_t>(r0 * grid.cols + c0)];
				const auto& p10 = grid.positions[static_cast<std::size_t>(r1 * grid.cols + c0)];
				const auto& p01 = grid.positions[static_cast<std::size_t>(r0 * grid.cols + c1)];
				const auto& p11 = grid.positions[static_cast<std::size_t>(r1 * grid.cols + c1)];

				const gen_model::gen_types::Point3 p =
					(p00 * (1.0f - fc) + p01 * fc) * (1.0f - fr) +
					(p10 * (1.0f - fc) + p11 * fc) * fr;
				const gen_model::gen_types::Point3 dir = gen_model::gen_types::normalize(p);

				const float broad = fractalNoise(p * settings.macroFeatureFrequency, settings.seed + 1543u);
				const float ridgeCracks = 1.0f - std::abs(fractalNoise(p * (settings.mediumFeatureFrequency * 2.0f), settings.seed + 7919u) * 2.0f - 1.0f);
				const float grain = (fractalNoise(p * settings.microFeatureFrequency, settings.seed + 12347u) - 0.5f) * settings.grainFeatureStrength;
				const float craterMacro = craterHeight(dir, features.macroCraters);
				const float craterMed = craterHeight(dir, features.mediumCraters);
				const float craterFine = craterHeight(dir, features.fineCraters);

				const auto blend = [](gen_model::gen_types::Point3 left, gen_model::gen_types::Point3 right, float amount) {
					return left * (1.0f - amount) + right * amount;
				};

				const float broadColor = fractalNoise(dir * (settings.macroFeatureFrequency * 2.0f), settings.seed + 18431u);
				const float mediumColor = fractalNoise(dir * settings.mediumFeatureFrequency, settings.seed + 19333u);
				const float ravineColor = 1.0f - fractalNoise(dir * (settings.mediumFeatureFrequency * 1.5f), settings.seed + 20707u);
				const float macroBasin = std::clamp(-craterMacro * 8.0f, 0.0f, 1.0f);
				const float macroRim = std::clamp(craterMacro * 8.0f, 0.0f, 1.0f);
				const float mediumBasin = std::clamp(-craterMed * 12.0f, 0.0f, 1.0f);
				const float stonePatch = std::clamp((mediumColor - 0.35f) * 1.8f, 0.0f, 1.0f);
				const float rav = std::clamp((ravineColor - 0.45f) * 1.8f, 0.0f, 1.0f);

				gen_model::gen_types::Point3 color = blend({26.0f, 31.0f, 36.0f}, {112.0f, 68.0f, 34.0f}, 0.18f + broadColor * 0.62f);
				color = blend(color, {108.0f, 101.0f, 83.0f}, mediumColor * 0.42f);
				color = blend(color, {150.0f, 82.0f, 38.0f}, macroRim * 0.65f);
				color = blend(color, {18.0f, 25.0f, 32.0f}, macroBasin * 0.75f);
				color = blend(color, {31.0f, 36.0f, 39.0f}, mediumBasin * 0.55f);
				color = blend(color, {16.0f, 22.0f, 28.0f}, rav * 0.62f);
				color = blend(color, {124.0f, 119.0f, 101.0f}, stonePatch * 0.35f);
				color = color + gen_model::gen_types::Point3{grain * 20.0f, grain * 20.0f, grain * 20.0f};

				const std::size_t texel = static_cast<std::size_t>(row * settings.textureWidth + col);
				const std::size_t offset = texel * 4;
				const float height = broad * settings.broadFeatureStrength
					+ (ridgeCracks - 0.5f) * settings.ridgeFeatureStrength
					+ grain
					+ craterFine
					+ craterMacro * 1.45f
					+ craterMed * 1.05f;
				heights[texel] = height;

				asset.texture.rgba[offset] = static_cast<std::uint8_t>(std::clamp(color.x, 0.0f, 255.0f));
				asset.texture.rgba[offset + 1] = static_cast<std::uint8_t>(std::clamp(color.y, 0.0f, 255.0f));
				asset.texture.rgba[offset + 2] = static_cast<std::uint8_t>(std::clamp(color.z, 0.0f, 255.0f));
				asset.texture.rgba[offset + 3] = 255;
			}
		}

		asset.normalMap.width = settings.textureWidth;
		asset.normalMap.height = settings.textureHeight;
		asset.normalMap.rgba.resize(texelCount * 4);
		const int lastCol = settings.textureWidth - 1;
		const int lastRow = settings.textureHeight - 1;
		for (int row = 0; row < settings.textureHeight; ++row) {
			const int prevRow = std::max(0, row - 1);
			const int nextRow = std::min(lastRow, row + 1);
			for (int col = 0; col < settings.textureWidth; ++col) {
				const int prevCol = col == 0 ? lastCol - 1 : col - 1;
				const int nextCol = col == lastCol ? 1 : col + 1;
				const float slopeU = (heights[static_cast<std::size_t>(row * settings.textureWidth + nextCol)] - heights[static_cast<std::size_t>(row * settings.textureWidth + prevCol)]) * settings.normalMapStrength;
				const float slopeV = (heights[static_cast<std::size_t>(nextRow * settings.textureWidth + col)] - heights[static_cast<std::size_t>(prevRow * settings.textureWidth + col)]) * settings.normalMapStrength;
				const gen_model::gen_types::Point3 normal = gen_model::gen_types::normalize({-slopeU, -slopeV, 1.0f});
				const std::size_t offset = static_cast<std::size_t>((row * settings.textureWidth + col) * 4);
				asset.normalMap.rgba[offset] = encodeNormalComponent(normal.x);
				asset.normalMap.rgba[offset + 1] = encodeNormalComponent(normal.y);
				asset.normalMap.rgba[offset + 2] = encodeNormalComponent(normal.z);
				asset.normalMap.rgba[offset + 3] = 255;
			}
		}
	}

	void generateTextures(
		gen_model::gen_types::AssetData& asset,
		const gen_model::asteroid::Settings& settings,
		const SurfaceFeatures& features
	) {
		const std::size_t texelCount = static_cast<std::size_t>(settings.textureWidth * settings.textureHeight);
		std::vector<float> heights(texelCount);
		asset.texture.width = settings.textureWidth;
		asset.texture.height = settings.textureHeight;
		asset.texture.rgba.resize(texelCount * 4);
		for (int row = 0; row < settings.textureHeight; ++row) {
			const float v = static_cast<float>(row) / static_cast<float>(settings.textureHeight - 1);
			for (int column = 0; column < settings.textureWidth; ++column) {
				const float u = static_cast<float>(column) / static_cast<float>(settings.textureWidth - 1);
				const gen_model::gen_types::Point3 direction = directionAt(u, v);
				const float height = surfaceHeight(direction, settings, features);
				const gen_model::gen_types::Point3 color = surfaceColor(direction, settings, features, height);
				const std::size_t texel = static_cast<std::size_t>(row * settings.textureWidth + column);
				const std::size_t offset = texel * 4;
				heights[texel] = height;
				asset.texture.rgba[offset] = static_cast<std::uint8_t>(std::clamp(color.x, 0.0f, 255.0f));
				asset.texture.rgba[offset + 1] = static_cast<std::uint8_t>(std::clamp(color.y, 0.0f, 255.0f));
				asset.texture.rgba[offset + 2] = static_cast<std::uint8_t>(std::clamp(color.z, 0.0f, 255.0f));
				asset.texture.rgba[offset + 3] = 255;
			}
		}

		asset.normalMap.width = settings.textureWidth;
		asset.normalMap.height = settings.textureHeight;
		asset.normalMap.rgba.resize(texelCount * 4);
		const int lastColumn = settings.textureWidth - 1;
		const int lastRow = settings.textureHeight - 1;
		for (int row = 0; row < settings.textureHeight; ++row) {
			const int previousRow = std::max(0, row - 1);
			const int nextRow = std::min(lastRow, row + 1);
			for (int column = 0; column < settings.textureWidth; ++column) {
				const int previousColumn = column == 0 ? lastColumn - 1 : column - 1;
				const int nextColumn = column == lastColumn ? 1 : column + 1;
				const float slopeU = (heights[static_cast<std::size_t>(row * settings.textureWidth + nextColumn)] - heights[static_cast<std::size_t>(row * settings.textureWidth + previousColumn)]) * settings.normalMapStrength;
				const float slopeV = (heights[static_cast<std::size_t>(nextRow * settings.textureWidth + column)] - heights[static_cast<std::size_t>(previousRow * settings.textureWidth + column)]) * settings.normalMapStrength;
				const gen_model::gen_types::Point3 normal = gen_model::gen_types::normalize({-slopeU, -slopeV, 1.0f});
				const std::size_t offset = static_cast<std::size_t>((row * settings.textureWidth + column) * 4);
				asset.normalMap.rgba[offset] = encodeNormalComponent(normal.x);
				asset.normalMap.rgba[offset + 1] = encodeNormalComponent(normal.y);
				asset.normalMap.rgba[offset + 2] = encodeNormalComponent(normal.z);
				asset.normalMap.rgba[offset + 3] = 255;
			}
		}
	}
}

gen_model::gen_types::AssetData gen_model::asteroid::generate(const gen_model::asteroid::Settings& settings) {
	validate(settings);
	gen_model::gen_types::AssetData asset;
	const SurfaceFeatures features = generateSurfaceFeatures(settings.seed, settings);
	SurfaceGrid grid;

	if (settings.shape == gen_model::asteroid::Shape::Faceted) {
		generateFacetedGeometry(asset.mesh, settings, grid);
		generateTextures(asset, settings, features);
		return asset;
	}
	if (settings.shape == gen_model::asteroid::Shape::Ring) {
		generateCavernGeometry(asset.mesh, settings, grid);
		generateProceduralTextures(asset, settings, grid, features);
		return asset;
	}
	if (settings.shape == gen_model::asteroid::Shape::Trench) {
		generateClawGeometry(asset.mesh, settings, grid);
		generateProceduralTextures(asset, settings, grid, features);
		return asset;
	}

	generateSphericalGeometry(asset.mesh, settings, features);
	generateTextures(asset, settings, features);
	return asset;
}
