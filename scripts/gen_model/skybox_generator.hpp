#pragma once

#include "skybox_palettes.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace gen_model::skybox {

	struct Settings {
		int width = 8192;
		int height = 4096;
		float exposureScale = 0.48f;
		float saturation = 0.62f;
		int sphereRings = 32;
		int sphereSectors = 64;
	};

	struct AuditResult {
		std::array<float, 3> meanRgb{0.0f, 0.0f, 0.0f};
		float meanLuma = 0.0f;
		float seamDiff = 0.0f;
		float turnDeltaRgb = 0.0f;
		float blackspotPct = 0.0f;
		bool passed = false;
	};

	struct GeneratedSkybox {
		gen_types::AssetData asset;
		Preset preset;
		AuditResult audit;
	};

	gen_types::MeshData buildUnitSphereMesh(int rings = 32, int sectors = 64);

	std::vector<std::uint8_t> linearToSrgbU8(
		const std::vector<noise::Color3>& linear,
		int width,
		int height,
		float exposure,
		float contrast,
		float saturation
	);

	AuditResult auditSkybox(
		const std::vector<std::uint8_t>& rgbU8,
		int width,
		int height,
		const Preset& preset
	);

	GeneratedSkybox generateSkyboxData(const Preset& preset, const Settings& settings = Settings{});

} // namespace gen_model::skybox
