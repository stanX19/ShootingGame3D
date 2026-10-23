#include "asteroid_station.hpp"
#include "asteroid_station_mesh.hpp"
#include "asteroid_station_texture.hpp"
#include "asteroid_faceted.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

static constexpr int ROCK_SEGMENTS = 20;
static constexpr int ROCK_SECTIONS = 9;
static constexpr float TAU = 6.28318530718f;
static constexpr float ENTRANCE_LIGHT_WIDTH = 0.242f;
static constexpr float ENTRANCE_LIGHT_HEIGHT = 0.192f;
static constexpr float ENTRANCE_LIGHT_THICKNESS = 0.030f;
static constexpr gen_model::gen_types::Point3 DOCK_FLOOR_CENTER{0.0f, -0.235f, 0.0f};
static constexpr gen_model::gen_types::Point3 DOCK_FLOOR_SIZE{0.64f, 0.045f, 0.58f};
static constexpr std::array<float, ROCK_SECTIONS> SECTION_Z{
	-0.72f, -0.58f, -0.42f, -0.23f, 0.0f, 0.23f, 0.42f, 0.58f, 0.72f
};

struct StationRockShell {
	std::array<std::array<gen_model::gen_types::Point3, ROCK_SEGMENTS>, ROCK_SECTIONS> outer;
	std::array<std::array<gen_model::gen_types::Point3, ROCK_SEGMENTS>, ROCK_SECTIONS> inner;
};

static bool hasRockCell(const int section, const int segment) {
	if (section < 0 || section >= ROCK_SECTIONS - 1)
		return false;
	const int wrapped = (segment + ROCK_SEGMENTS) % ROCK_SEGMENTS;
	const bool narrowBreach = section >= 2 && section <= 5 && wrapped >= 4 && wrapped <= 5;
	const bool broadBreach = section >= 3 && section <= 4 && wrapped >= 3 && wrapped <= 6;
	return !narrowBreach && !broadBreach;
}

static StationRockShell makeRockShell(const std::uint32_t seed) {
	StationRockShell shell;
	const float phase = static_cast<float>(seed % 1000) * 0.017f;
	for (int section = 0; section < ROCK_SECTIONS; ++section) {
		const float z = SECTION_Z[section];
		const float chamber = 1.0f - std::abs(z) / 0.72f;
		for (int segment = 0; segment < ROCK_SEGMENTS; ++segment) {
			const float angle = TAU * static_cast<float>(segment) / ROCK_SEGMENTS;
			const float fracture = 1.0f + 0.11f * std::sin(angle * 3.0f + phase)
				+ 0.065f * std::cos(angle * 7.0f + section * 1.7f);
			const float shoulder = 0.78f + 0.22f * chamber;
			shell.outer[section][segment] = {
				std::cos(angle) * 0.73f * shoulder * fracture,
				std::sin(angle) * 0.53f * shoulder * fracture,
				z + 0.035f * std::sin(angle * 4.0f + phase + section)
			};
			shell.inner[section][segment] = {
				std::cos(angle) * (0.22f + chamber * 0.18f),
				std::sin(angle) * (0.17f + chamber * 0.13f), z
			};
		}
	}
	return shell;
}

static void addRockEnd(
	gen_model::asteroid::station::detail::MeshBuilder& builder,
	const StationRockShell& shell, const int section, const int segment, const float direction
) {
	const int next = (segment + 1) % ROCK_SEGMENTS;
	builder.addQuad({
		shell.outer[section][segment], shell.outer[section][next],
		shell.inner[section][next], shell.inner[section][segment]
	}, {0.0f, 0.0f, direction}, gen_model::asteroid::station::detail::Surface::Rock);
}

static void addRockRim(
	gen_model::asteroid::station::detail::MeshBuilder& builder,
	const StationRockShell& shell, const int section, const int edge, const float direction
) {
	const int wrapped = edge % ROCK_SEGMENTS;
	const float angle = TAU * static_cast<float>(wrapped) / ROCK_SEGMENTS;
	const gen_model::gen_types::Point3 outward{-std::sin(angle) * direction, std::cos(angle) * direction, 0.0f};
	builder.addQuad({
		shell.outer[section][wrapped], shell.outer[section + 1][wrapped],
		shell.inner[section + 1][wrapped], shell.inner[section][wrapped]
	}, outward, gen_model::asteroid::station::detail::Surface::Rock);
}

static void addRockCell(
	gen_model::asteroid::station::detail::MeshBuilder& builder,
	const StationRockShell& shell, const int section, const int segment
) {
	const int next = (segment + 1) % ROCK_SEGMENTS;
	const float angle = TAU * (static_cast<float>(segment) + 0.5f) / ROCK_SEGMENTS;
	const gen_model::gen_types::Point3 outward{std::cos(angle), std::sin(angle), 0.0f};
	const gen_model::gen_types::Point2 uvMin{
		static_cast<float>(segment) / ROCK_SEGMENTS, static_cast<float>(section) / (ROCK_SECTIONS - 1)
	};
	const gen_model::gen_types::Point2 uvMax{
		static_cast<float>(segment + 1) / ROCK_SEGMENTS, static_cast<float>(section + 1) / (ROCK_SECTIONS - 1)
	};
	builder.addQuad({
		shell.outer[section][segment], shell.outer[section][next],
		shell.outer[section + 1][next], shell.outer[section + 1][segment]
	}, outward, gen_model::asteroid::station::detail::Surface::Rock, uvMin, uvMax);
	builder.addQuad({
		shell.inner[section][segment], shell.inner[section][next],
		shell.inner[section + 1][next], shell.inner[section + 1][segment]
	}, outward * -1.0f, gen_model::asteroid::station::detail::Surface::Rock, uvMin, uvMax);
	if (!hasRockCell(section - 1, segment))
		addRockEnd(builder, shell, section, segment, -1.0f);
	if (!hasRockCell(section + 1, segment))
		addRockEnd(builder, shell, section + 1, segment, 1.0f);
	if (!hasRockCell(section, segment - 1))
		addRockRim(builder, shell, section, segment, -1.0f);
	if (!hasRockCell(section, segment + 1))
		addRockRim(builder, shell, section, segment + 1, 1.0f);
}

static void addRock(
	gen_model::asteroid::station::detail::MeshBuilder& builder, const std::uint32_t seed
) {
	const StationRockShell shell = makeRockShell(seed);
	for (int section = 0; section < ROCK_SECTIONS - 1; ++section) {
		for (int segment = 0; segment < ROCK_SEGMENTS; ++segment) {
			if (hasRockCell(section, segment))
				addRockCell(builder, shell, section, segment);
		}
	}
}

static void addFrame(
	gen_model::asteroid::station::detail::MeshBuilder& builder, const float z,
	const float width, const float height, const float thickness, const float depth,
	const gen_model::asteroid::station::detail::Surface surface
) {
	std::array<gen_model::gen_types::Point3, 8> outer;
	std::array<gen_model::gen_types::Point3, 8> inner;
	for (int index = 0; index < 8; ++index) {
		const float angle = TAU * static_cast<float>(index) / 8;
		outer[index] = {width * std::cos(angle), height * std::sin(angle), z - depth * 0.5f};
		inner[index] = {(width - thickness) * std::cos(angle), (height - thickness) * std::sin(angle), z - depth * 0.5f};
	}
	const gen_model::gen_types::Point3 offset{0.0f, 0.0f, depth};
	for (int index = 0; index < 8; ++index) {
		const int next = (index + 1) % 8;
		const gen_model::gen_types::Point3 radial{outer[index].x + outer[next].x, outer[index].y + outer[next].y, 0.0f};
		builder.addQuad({outer[index], outer[next], inner[next], inner[index]}, {0, 0, -1}, surface);
		builder.addQuad({outer[index] + offset, outer[next] + offset, inner[next] + offset, inner[index] + offset}, {0, 0, 1}, surface);
		builder.addQuad({outer[index], outer[next], outer[next] + offset, outer[index] + offset}, radial, surface);
		builder.addQuad({inner[index], inner[next], inner[next] + offset, inner[index] + offset}, radial * -1.0f, surface);
	}
}

static void addEntranceThreshold(
	gen_model::asteroid::station::detail::MeshBuilder& builder, const float direction
) {
	std::array<gen_model::gen_types::Point3, 5> front;
	std::array<gen_model::gen_types::Point3, 5> back;
	std::array<gen_model::gen_types::Point3, 5> foundation;
	const gen_model::gen_types::Point3 underside{0.0f, -0.022f, 0.0f};
	// A raised sill keeps the deck above the rock at the tunnel mouth.
	const float sillHeight = ENTRANCE_LIGHT_HEIGHT - ENTRANCE_LIGHT_THICKNESS - 0.01f;
	for (int index = 0; index < 5; ++index) {
		const float angle = TAU * 0.5f + TAU * static_cast<float>(index) / 8.0f;
		front[index] = {
			std::cos(angle) * (ENTRANCE_LIGHT_WIDTH - ENTRANCE_LIGHT_THICKNESS),
			std::sin(angle) * sillHeight, direction * 0.810f
		};
		back[index] = {
			std::cos(angle) * (DOCK_FLOOR_SIZE.x * 0.5f - 0.02f),
			std::sin(angle) * std::abs(DOCK_FLOOR_CENTER.y + DOCK_FLOOR_SIZE.y * 0.5f), direction * DOCK_FLOOR_SIZE.z * 0.5f
		};
		foundation[index] = {back[index].x, DOCK_FLOOR_CENTER.y, back[index].z};
	}
	const auto surface = gen_model::asteroid::station::detail::Surface::DarkMetal;
	for (int index = 0; index < 4; ++index) {
		const int next = index + 1;
		builder.addQuad({front[index], front[next], back[next], back[index]}, {0, 1, 0}, surface);
		builder.addQuad({front[index] + underside, front[next] + underside, foundation[next], foundation[index]}, {0, -1, 0}, surface);
		builder.addQuad({front[index], front[next], front[next] + underside, front[index] + underside}, {0, 0, direction}, surface);
		builder.addQuad({back[index], back[next], foundation[next], foundation[index]}, {0, 0, -direction}, surface);
	}
	for (const int edge : {0, 4}) {
		const float side = edge == 0 ? -1.0f : 1.0f;
		builder.addQuad({front[edge], back[edge], foundation[edge], front[edge] + underside}, {side, 0, 0}, surface);
	}
}

static void addEntrance(
	gen_model::asteroid::station::detail::MeshBuilder& builder, const float direction
) {
	addFrame(builder, direction * 0.765f, 0.277f, 0.227f, 0.055f, 0.035f,
		gen_model::asteroid::station::detail::Surface::Structure);
	addFrame(builder, direction * 0.790f, ENTRANCE_LIGHT_WIDTH, ENTRANCE_LIGHT_HEIGHT, ENTRANCE_LIGHT_THICKNESS, 0.018f,
		gen_model::asteroid::station::detail::Surface::OrangeLight);
	addEntranceThreshold(builder, direction);
	for (const float side : {-1.0f, 1.0f}) {
		builder.addBox({side * 0.28f, -0.13f, direction * 0.76f}, {0.07f, 0.10f, 0.12f},
			gen_model::asteroid::station::detail::Surface::DarkMetal);
		builder.addBox({side * 0.28f, -0.13f, direction * 0.824f}, {0.038f, 0.06f, 0.01f},
			gen_model::asteroid::station::detail::Surface::BlueLight);
	}
}

static void addDocks(gen_model::asteroid::station::detail::MeshBuilder& builder) {
	builder.addBox(DOCK_FLOOR_CENTER, DOCK_FLOOR_SIZE,
		gen_model::asteroid::station::detail::Surface::DarkMetal);
	builder.addBox({0.22f, -0.01f, 0.0f}, {0.045f, 0.24f, 0.32f},
		gen_model::asteroid::station::detail::Surface::Structure);
	builder.addBox({0.22f, -0.175f, 0.0f}, {0.075f, 0.13f, 0.35f},
		gen_model::asteroid::station::detail::Surface::DarkMetal);
	for (const float z : {-0.21f, 0.21f}) {
		builder.addBox({-0.255f, -0.18f, z}, {0.17f, 0.05f, 0.12f},
			gen_model::asteroid::station::detail::Surface::Structure);
		builder.addBox({-0.245f, -0.153f, z}, {0.10f, 0.008f, 0.016f},
			gen_model::asteroid::station::detail::Surface::BlueLight);
		builder.addBeam({-0.29f, -0.235f, z}, {-0.29f, 0.19f, z}, 0.03f, 0.035f,
			gen_model::asteroid::station::detail::Surface::Structure);
	}
	for (const float z : {-0.28f, 0.0f, 0.28f}) {
		builder.addBox({0.0f, -0.205f, z}, {0.14f, 0.014f, 0.028f},
			gen_model::asteroid::station::detail::Surface::Hazard);
	}
	builder.addBeam({-0.30f, 0.205f, 0.0f}, {0.27f, 0.205f, 0.0f}, 0.04f, 0.045f,
		gen_model::asteroid::station::detail::Surface::Structure);
	builder.addBox({0.247f, 0.075f, 0.0f}, {0.01f, 0.025f, 0.22f},
		gen_model::asteroid::station::detail::Surface::BlueLight);
}

static void addRefineryTank(
	gen_model::asteroid::station::detail::MeshBuilder& builder, const float z, const float top
) {
	builder.addBox({-0.50f, 0.29f, z}, {0.24f, 0.12f, 0.24f},
		gen_model::asteroid::station::detail::Surface::DarkMetal);
	builder.addCylinder({-0.50f, 0.31f, z}, {-0.50f, top, z}, 0.095f,
		gen_model::asteroid::station::detail::Surface::Structure);
	for (const float y : {0.37f, top - 0.035f}) {
		builder.addCylinder({-0.50f, y, z}, {-0.50f, y + 0.025f, z}, 0.106f,
			gen_model::asteroid::station::detail::Surface::DarkMetal);
	}
	builder.addCylinder({-0.50f, top - 0.01f, z}, {-0.50f, top + 0.016f, z}, 0.055f,
		gen_model::asteroid::station::detail::Surface::OrangeLight);
}

static void addExterior(gen_model::asteroid::station::detail::MeshBuilder& builder) {
	addRefineryTank(builder, -0.25f, 0.68f);
	addRefineryTank(builder, 0.25f, 0.55f);
	builder.addBeam({-0.50f, 0.265f, -0.50f}, {-0.50f, 0.265f, 0.50f}, 0.08f, 0.09f,
		gen_model::asteroid::station::detail::Surface::Structure);
	builder.addBox({-0.78f, -0.10f, 0.0f}, {0.54f, 0.055f, 0.54f},
		gen_model::asteroid::station::detail::Surface::Structure);
	for (const float z : {-0.22f, 0.0f, 0.22f}) {
		builder.addBox({-1.04f, -0.075f, z}, {0.23f, 0.045f, 0.075f},
			gen_model::asteroid::station::detail::Surface::DarkMetal);
		builder.addBox({-1.04f, -0.049f, z}, {0.15f, 0.008f, 0.012f},
			gen_model::asteroid::station::detail::Surface::BlueLight);
	}
	for (int index = 0; index < 5; ++index) {
		const float z = -0.24f + static_cast<float>(index) * 0.12f;
		builder.addBeam({-0.51f, 0.24f, z}, {-0.80f, 0.24f, z}, 0.04f, 0.055f,
			gen_model::asteroid::station::detail::Surface::Structure);
		builder.addBox({-0.80f, 0.32f, z}, {0.22f, 0.17f, 0.025f},
			gen_model::asteroid::station::detail::Surface::DarkMetal);
	}
	builder.addBeam({-0.51f, 0.37f, 0.03f}, {0.48f, 0.37f, 0.03f}, 0.055f, 0.07f,
		gen_model::asteroid::station::detail::Surface::Structure);
	builder.addBox({-0.02f, 0.42f, 0.03f}, {0.16f, 0.06f, 0.08f},
		gen_model::asteroid::station::detail::Surface::DarkMetal);
	builder.addBeam({-0.51f, 0.38f, -0.19f}, {-0.07f, 0.30f, -0.19f}, 0.04f, 0.045f,
		gen_model::asteroid::station::detail::Surface::Structure);
}

static void centerAndNormalize(gen_model::asteroid::station::Result& result) {
	gen_model::gen_types::Point3 minimum = result.asset.mesh.positions.front();
	gen_model::gen_types::Point3 maximum = minimum;
	for (const auto point : result.asset.mesh.positions) {
		minimum = {std::min(minimum.x, point.x), std::min(minimum.y, point.y), std::min(minimum.z, point.z)};
		maximum = {std::max(maximum.x, point.x), std::max(maximum.y, point.y), std::max(maximum.z, point.z)};
	}
	const gen_model::gen_types::Point3 center = (minimum + maximum) * 0.5f;
	float radiusSquared = 0.0f;
	for (const auto point : result.asset.mesh.positions)
		radiusSquared = std::max(radiusSquared, gen_model::gen_types::dot(point - center, point - center));
	const float scale = 1.0f / std::sqrt(radiusSquared);
	for (auto& point : result.asset.mesh.positions)
		point = (point - center) * scale;
	for (auto& point : result.mainRoute)
		point = (point - center) * scale;
	for (auto& point : result.sideRoute)
		point = (point - center) * scale;
	result.mainClearance = 0.105f * scale;
	result.sideClearance = 0.028f * scale;
}

gen_model::asteroid::station::Settings gen_model::asteroid::station::settings() {
	return {16537, 1024, 1024};
}

gen_model::asteroid::station::Result gen_model::asteroid::station::generate(const Settings& settings) {
	if (settings.textureWidth < 64 || settings.textureWidth > 4096
		|| settings.textureHeight < 64 || settings.textureHeight > 4096 || settings.textureHeight % 2 != 0)
		throw std::invalid_argument("Station maps require width 64..4096 and even height 64..4096");
	auto rockSettings = gen_model::asteroid::faceted::settings();
	rockSettings.seed = settings.seed;
	rockSettings.textureWidth = settings.textureWidth;
	rockSettings.textureHeight = settings.textureHeight / 2;
	const auto rock = gen_model::asteroid::generate(rockSettings);
	detail::MeshBuilder builder;
	addRock(builder, settings.seed);
	addEntrance(builder, -1.0f);
	addEntrance(builder, 1.0f);
	addDocks(builder);
	addExterior(builder);
	Result result;
	result.asset.mesh = builder.finish();
	result.mainRoute = {{{0.0f, 0.0f, -1.2f}, {0.0f, 0.0f, 1.2f}}};
	result.sideRoute = {{{0.0f, 0.0f, -0.50f}, {0.30f, 0.0f, -0.20f}, {0.31f, 0.0f, -0.10f},
		{0.31f, 0.0f, 0.10f}, {0.30f, 0.0f, 0.20f}, {0.0f, 0.0f, 0.50f}}};
	detail::generateTextures(result.asset, rock);
	centerAndNormalize(result);
	return result;
}

gen_model::asteroid::station::Result gen_model::asteroid::station::generate() {
	return generate(settings());
}
