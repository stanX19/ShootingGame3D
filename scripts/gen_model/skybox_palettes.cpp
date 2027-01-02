#include "skybox_palettes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace {
	constexpr std::array<gen_model::skybox::PaletteFamily, 10> PALETTES = {{
		{
			"amber_cobalt",
			{0.0010f, 0.0022f, 0.0068f}, {0.0010f, 0.0052f, 0.0135f}, {0.0004f, 0.0006f, 0.0022f},
			{0.012f, 0.042f, 0.145f}, {0.016f, 0.145f, 0.215f}, {0.082f, 0.420f, 0.540f},
			{0.540f, 0.165f, 0.036f}, {1.000f, 0.450f, 0.110f}, {0.028f, 0.090f, 0.225f},
			{0.022f, 0.010f, 0.006f}, {0.18f, 0.44f, 0.88f}, {0.95f, 0.80f, 0.60f}
		},
		{
			"ember_indigo",
			{0.0007f, 0.0014f, 0.0046f}, {0.0010f, 0.0038f, 0.0110f}, {0.0004f, 0.0004f, 0.0016f},
			{0.010f, 0.034f, 0.138f}, {0.014f, 0.132f, 0.205f}, {0.075f, 0.370f, 0.515f},
			{0.580f, 0.140f, 0.028f}, {1.000f, 0.380f, 0.082f}, {0.030f, 0.125f, 0.220f},
			{0.020f, 0.008f, 0.005f}, {0.16f, 0.42f, 0.92f}, {0.85f, 0.90f, 1.00f}
		},
		{
			"crimson_cyan",
			{0.0010f, 0.0016f, 0.0052f}, {0.0016f, 0.0035f, 0.0105f}, {0.0008f, 0.0005f, 0.0016f},
			{0.010f, 0.052f, 0.120f}, {0.018f, 0.155f, 0.185f}, {0.070f, 0.400f, 0.460f},
			{0.560f, 0.058f, 0.095f}, {1.000f, 0.220f, 0.195f}, {0.025f, 0.115f, 0.185f},
			{0.024f, 0.008f, 0.010f}, {0.18f, 0.50f, 0.78f}, {0.98f, 0.80f, 0.72f}
		},
		{
			"gold_violet",
			{0.0012f, 0.0012f, 0.0056f}, {0.0028f, 0.0024f, 0.0115f}, {0.0007f, 0.0005f, 0.0020f},
			{0.048f, 0.022f, 0.145f}, {0.098f, 0.042f, 0.215f}, {0.260f, 0.130f, 0.460f},
			{0.580f, 0.300f, 0.042f}, {1.000f, 0.680f, 0.210f}, {0.125f, 0.052f, 0.265f},
			{0.022f, 0.012f, 0.014f}, {0.42f, 0.24f, 0.84f}, {1.00f, 0.86f, 0.62f}
		},
		{
			"magenta_teal",
			{0.0010f, 0.0016f, 0.0050f}, {0.0020f, 0.0026f, 0.0110f}, {0.0004f, 0.0009f, 0.0024f},
			{0.008f, 0.055f, 0.105f}, {0.016f, 0.165f, 0.185f}, {0.075f, 0.440f, 0.430f},
			{0.480f, 0.068f, 0.285f}, {0.960f, 0.250f, 0.560f}, {0.120f, 0.036f, 0.175f},
			{0.022f, 0.008f, 0.016f}, {0.22f, 0.56f, 0.72f}, {1.00f, 0.76f, 0.88f}
		},
		{
			"coral_sapphire",
			{0.0009f, 0.0018f, 0.0062f}, {0.0014f, 0.0040f, 0.0130f}, {0.0006f, 0.0005f, 0.0018f},
			{0.014f, 0.036f, 0.155f}, {0.024f, 0.088f, 0.225f}, {0.105f, 0.250f, 0.520f},
			{0.560f, 0.135f, 0.075f}, {1.000f, 0.410f, 0.235f}, {0.068f, 0.048f, 0.195f},
			{0.022f, 0.010f, 0.009f}, {0.24f, 0.44f, 0.90f}, {1.00f, 0.80f, 0.66f}
		},
		{
			"copper_glacial",
			{0.0008f, 0.0020f, 0.0058f}, {0.0012f, 0.0058f, 0.0125f}, {0.0005f, 0.0006f, 0.0016f},
			{0.018f, 0.056f, 0.125f}, {0.042f, 0.155f, 0.235f}, {0.165f, 0.420f, 0.560f},
			{0.490f, 0.160f, 0.052f}, {0.950f, 0.455f, 0.185f}, {0.038f, 0.120f, 0.205f},
			{0.020f, 0.011f, 0.007f}, {0.34f, 0.62f, 0.92f}, {0.95f, 0.92f, 0.86f}
		},
		{
			"amethyst_emerald",
			{0.0008f, 0.0018f, 0.0046f}, {0.0020f, 0.0028f, 0.0105f}, {0.0004f, 0.0012f, 0.0020f},
			{0.008f, 0.062f, 0.088f}, {0.016f, 0.165f, 0.145f}, {0.078f, 0.420f, 0.340f},
			{0.310f, 0.085f, 0.460f}, {0.760f, 0.340f, 0.950f}, {0.040f, 0.135f, 0.145f},
			{0.014f, 0.010f, 0.020f}, {0.22f, 0.62f, 0.58f}, {0.90f, 0.80f, 1.00f}
		},
		{
			"scarlet_obsidian",
			{0.0008f, 0.0010f, 0.0034f}, {0.0016f, 0.0022f, 0.0078f}, {0.0006f, 0.0003f, 0.0010f},
			{0.018f, 0.028f, 0.082f}, {0.046f, 0.066f, 0.125f}, {0.165f, 0.215f, 0.340f},
			{0.580f, 0.062f, 0.032f}, {1.000f, 0.240f, 0.078f}, {0.095f, 0.024f, 0.055f},
			{0.020f, 0.007f, 0.005f}, {0.40f, 0.48f, 0.72f}, {1.00f, 0.64f, 0.46f}
		},
		{
			"cerulean_peach",
			{0.0008f, 0.0018f, 0.0062f}, {0.0014f, 0.0046f, 0.0140f}, {0.0006f, 0.0008f, 0.0024f},
			{0.012f, 0.048f, 0.165f}, {0.022f, 0.140f, 0.245f}, {0.110f, 0.390f, 0.580f},
			{0.520f, 0.215f, 0.105f}, {1.000f, 0.580f, 0.355f}, {0.042f, 0.110f, 0.245f},
			{0.020f, 0.012f, 0.010f}, {0.22f, 0.52f, 0.94f}, {1.00f, 0.88f, 0.76f}
		}
	}};

	constexpr std::array<gen_model::skybox::noise::Color3, 5> DRIFT_PALETTE = {{
		{0.58f, 0.34f, 0.22f},
		{0.54f, 0.28f, 0.38f},
		{0.38f, 0.28f, 0.52f},
		{0.56f, 0.50f, 0.26f},
		{0.24f, 0.48f, 0.42f}
	}};

	constexpr std::array<gen_model::skybox::noise::Color3, 5> POCKET_PALETTE = {{
		{0.44f, 0.22f, 0.72f},
		{0.70f, 0.20f, 0.34f},
		{0.76f, 0.58f, 0.18f},
		{0.18f, 0.60f, 0.42f},
		{0.22f, 0.48f, 0.80f}
	}};

	struct HostCloud {
		gen_model::gen_types::Point3 dir{};
		gen_model::skybox::noise::Color3 col{};
	};

	gen_model::skybox::noise::Color3 normalizeColorVec(gen_model::skybox::noise::Color3 col) {
		const float len = std::max(std::sqrt(col.r * col.r + col.g * col.g + col.b * col.b), 1e-4f);
		return gen_model::skybox::noise::mulColor(col, 1.0f / len);
	}

	bool farEnoughFromAll(
		gen_model::gen_types::Point3 candidate,
		const std::vector<gen_model::gen_types::Point3>& chosen,
		float maxCos
	) {
		for (const auto& prev : chosen) {
			if (gen_model::gen_types::dot(candidate, prev) >= maxCos) {
				return false;
			}
		}
		return true;
	}

	gen_model::skybox::noise::Color3 pickPocketTint(
		gen_model::skybox::noise::SeedRng& rng,
		const gen_model::skybox::noise::Color3& hostCol
	) {
		const auto hostNorm = normalizeColorVec(hostCol);
		std::vector<gen_model::skybox::noise::Color3> choices;
		for (const auto& cand : POCKET_PALETTE) {
			const auto cn = normalizeColorVec(cand);
			const float similarity = cn.r * hostNorm.r + cn.g * hostNorm.g + cn.b * hostNorm.b;
			if (similarity <= 0.90f) {
				choices.push_back(cand);
			}
		}
		const std::size_t poolSize = choices.empty() ? POCKET_PALETTE.size() : choices.size();
		const float tintScale = rng.uniformFloat(0.42f, 0.66f);
		const int pickIdx = rng.uniformInt(0, static_cast<int>(poolSize));
		const auto base = choices.empty()
			? POCKET_PALETTE[static_cast<std::size_t>(pickIdx)]
			: choices[static_cast<std::size_t>(pickIdx)];
		return gen_model::skybox::noise::mulColor(base, tintScale);
	}

	gen_model::gen_types::Point3 pickPocketDirection(
		gen_model::skybox::noise::SeedRng& rng,
		gen_model::gen_types::Point3 hostDir,
		const std::vector<gen_model::gen_types::Point3>& chosenDirs,
		float maxCos
	) {
		gen_model::gen_types::Point3 pocketDir = gen_model::skybox::noise::normalizeVec(
			hostDir + gen_model::skybox::noise::randomUnitVec(rng) * rng.uniformFloat(0.10f, 0.30f)
		);
		for (int attempt = 0; attempt < 10; ++attempt) {
			const auto candidate = gen_model::skybox::noise::normalizeVec(
				hostDir + gen_model::skybox::noise::randomUnitVec(rng) * rng.uniformFloat(0.10f, 0.30f)
			);
			if (farEnoughFromAll(candidate, chosenDirs, maxCos)) {
				return candidate;
			}
		}
		return pocketDir;
	}

	std::vector<gen_model::skybox::ColorLobe> buildColorPockets(
		gen_model::skybox::noise::SeedRng& rng,
		const std::array<HostCloud, 3>& hosts
	) {
		const int pocketCount = rng.uniformInt(2, 4);
		const float maxCos = std::cos(0.55f);
		std::vector<gen_model::skybox::ColorLobe> pockets;
		std::vector<gen_model::gen_types::Point3> chosenDirs;
		pockets.reserve(static_cast<std::size_t>(pocketCount));

		for (int i = 0; i < pocketCount; ++i) {
			const HostCloud& host = hosts[static_cast<std::size_t>(i % 3)];
			const auto tint = pickPocketTint(rng, host.col);
			const auto pocketDir = pickPocketDirection(rng, host.dir, chosenDirs, maxCos);
			chosenDirs.push_back(pocketDir);
			pockets.push_back({pocketDir, rng.uniformFloat(38.0f, 78.0f), tint});
		}
		return pockets;
	}

	gen_model::skybox::GalaxySpec buildHeroGalaxy(
		gen_model::skybox::noise::SeedRng& rng,
		const gen_model::skybox::PaletteFamily& pal,
		const gen_model::gen_types::Point3& galNormal,
		const gen_model::gen_types::Point3& voidDir,
		float hueHero,
		float hueBand
	) {
		constexpr std::array<float, 3> ARM_CHOICES = {2.0f, 2.0f, 3.0f};
		const float gHue = hueBand + rng.uniformFloat(-0.22f, 0.22f);
		const float gScale = 0.86f;
		const gen_model::skybox::noise::Color3 starlightCool{0.76f, 0.80f, 0.88f};
		const gen_model::skybox::noise::Color3 starlightWarm{0.96f, 0.90f, 0.82f};
		const auto rawArm = gen_model::skybox::noise::rotateHueRgb(pal.galArm, gHue);
		const auto rawCore = gen_model::skybox::noise::rotateHueRgb(pal.galCore, hueHero * 0.35f + rng.uniformFloat(-0.12f, 0.12f));
		const float twistSign = (rng.uniform01() < 0.5) ? 1.0f : -1.0f;

		return {
			gen_model::skybox::noise::normalizeVec(voidDir + gen_model::skybox::noise::randomUnitVec(rng) * 0.28f),
			gen_model::skybox::noise::normalizeVec(galNormal + gen_model::skybox::noise::randomUnitVec(rng) * 0.95f),
			rng.uniformFloat(0.0f, 2.0f * std::numbers::pi_v<float>),
			rng.uniformFloat(0.24f, 0.36f),
			rng.uniformFloat(0.42f, 0.92f),
			ARM_CHOICES[static_cast<std::size_t>(rng.uniformInt(0, 3))],
			rng.uniformFloat(1.8f, 5.2f),
			rng.uniformFloat(42.0f, 68.0f),
			gen_model::skybox::noise::mulColor(gen_model::skybox::noise::mixColor(starlightCool, rawArm, 0.38f), gScale),
			gen_model::skybox::noise::mulColor(gen_model::skybox::noise::mixColor(starlightWarm, rawCore, 0.32f), gScale),
			rng.uniformFloat(4.5f, 16.0f) * twistSign
		};
	}

	std::vector<gen_model::skybox::ColorLobe> buildExtraLobes(
		gen_model::skybox::noise::SeedRng& rng,
		const gen_model::skybox::PaletteFamily& pal,
		gen_model::gen_types::Point3 voidDir,
		gen_model::gen_types::Point3 secDir,
		gen_model::gen_types::Point3 tealDir,
		float hueHero,
		float hueBand
	) {
		std::vector<gen_model::skybox::ColorLobe> lobes;
		lobes.reserve(5);
		for (int i = 0; i < 5; ++i) {
			const auto anchor = (i < 2) ? voidDir : ((i < 4) ? secDir : tealDir);
			const auto dir = gen_model::skybox::noise::normalizeVec(
				anchor + gen_model::skybox::noise::randomUnitVec(rng) * rng.uniformFloat(0.55f, 0.95f)
			);
			const float power = rng.uniformFloat(2.0f, 3.8f);
			const bool warm = (i == 1 || i == 4);
			const auto col = warm
				? gen_model::skybox::noise::mulColor(
					gen_model::skybox::noise::rotateHueRgb(pal.heroMid, hueHero + rng.uniformFloat(-0.18f, 0.18f)),
					rng.uniformFloat(0.28f, 0.44f)
				)
				: gen_model::skybox::noise::mulColor(
					gen_model::skybox::noise::rotateHueRgb(pal.bandMid, hueBand + rng.uniformFloat(-0.45f, 0.45f)),
					rng.uniformFloat(0.38f, 0.62f)
				);
			lobes.push_back({dir, power, col});
		}
		return lobes;
	}

	std::vector<gen_model::skybox::ColorLobe> buildFillerClouds(
		gen_model::skybox::noise::SeedRng& rng,
		const gen_model::skybox::PaletteFamily& pal,
		float hueHero,
		float hueBand
	) {
		const int count = rng.uniformInt(16, 22);
		std::vector<gen_model::skybox::ColorLobe> clouds;
		clouds.reserve(static_cast<std::size_t>(count));
		for (int i = 0; i < count; ++i) {
			const float yBase = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
			const float ring = std::sqrt(std::max(0.0f, 1.0f - yBase * yBase));
			const float angle = 2.3999632f * static_cast<float>(i);
			const gen_model::gen_types::Point3 fibDir{std::cos(angle) * ring, yBase, std::sin(angle) * ring};
			const auto dir = gen_model::skybox::noise::normalizeVec(
				fibDir + gen_model::skybox::noise::randomUnitVec(rng) * 0.34f
			);
			const float power = rng.uniformFloat(3.0f, 7.2f);
			const gen_model::skybox::noise::Color3 base = (i % 3 != 0)
				? gen_model::skybox::noise::mixColor(
					gen_model::skybox::noise::rotateHueRgb({0.24f, 0.34f, 0.54f}, rng.uniformFloat(-0.18f, 0.18f)),
					gen_model::skybox::noise::rotateHueRgb(pal.bandMid, hueBand + rng.uniformFloat(-0.18f, 0.18f)),
					0.50f
				)
				: gen_model::skybox::noise::mixColor(
					gen_model::skybox::noise::rotateHueRgb(pal.heroMid, hueHero + rng.uniformFloat(-0.14f, 0.14f)),
					pal.secCol,
					0.58f
				);
			clouds.push_back({dir, power, gen_model::skybox::noise::mulColor(base, rng.uniformFloat(0.68f, 1.05f))});
		}
		return clouds;
	}
	void applyArchetypeFeature(
		gen_model::skybox::Preset& preset,
		gen_model::skybox::noise::SeedRng& rng,
		const gen_model::skybox::PaletteFamily& pal,
		const gen_model::skybox::noise::Basis& basis,
		const gen_model::gen_types::Point3& galNormal,
		gen_model::gen_types::Point3& heroDir,
		gen_model::gen_types::Point3& voidDir,
		float hueHero,
		float hueBand
	) {
		if (preset.archetype == gen_model::skybox::Archetype::BlackHole) {
			const gen_model::gen_types::Point3 bhDir = gen_model::skybox::noise::normalizeVec({heroDir.x, std::clamp(heroDir.y, -0.45f, 0.45f), heroDir.z});
			heroDir = bhDir;
			voidDir = gen_model::skybox::noise::normalizeVec(bhDir * -1.0f + gen_model::skybox::noise::randomUnitVec(rng) * 0.22f);
			preset.galaxies[0].dir = gen_model::skybox::noise::normalizeVec(voidDir + gen_model::skybox::noise::randomUnitVec(rng) * 0.25f);
			preset.blackHole = gen_model::skybox::BlackHoleSpec{bhDir, rng.uniformFloat(0.032f, 0.042f), rng.uniformFloat(12.0f, 15.0f), 4.4f, 6.8f, 0.06f};
			return;
		}
		if (preset.archetype != gen_model::skybox::Archetype::SupernovaShell) {
			return;
		}
		const auto bias = gen_model::skybox::noise::normalizeVec(
			basis.u * rng.uniformFloat(-1.0f, 1.0f) + basis.v * rng.uniformFloat(-1.0f, 1.0f) + galNormal * 0.35f
		);
		preset.supernova = gen_model::skybox::SupernovaSpec{
			heroDir, rng.uniformFloat(0.44f, 0.56f), rng.uniformFloat(0.055f, 0.085f), bias,
			gen_model::skybox::noise::rotateHueRgb(pal.heroMid, hueHero),
			gen_model::skybox::noise::rotateHueRgb(pal.filament, hueBand),
			gen_model::skybox::noise::rotateHueRgb(pal.heroCore, hueHero * 0.5f)
		};
	}

	void populatePresetFields(
		gen_model::skybox::Preset& preset,
		gen_model::skybox::noise::SeedRng& rng,
		const gen_model::skybox::PaletteFamily& pal,
		gen_model::gen_types::Point3 heroDir,
		gen_model::gen_types::Point3 tealDir,
		gen_model::gen_types::Point3 voidDir,
		gen_model::gen_types::Point3 secDir,
		float hueHero,
		float hueBand
	) {
		preset.warp = rng.uniformFloat(0.10f, 0.16f);
		preset.bandWarp = rng.uniformFloat(0.20f, 0.30f);
		preset.bandWidthWide = rng.uniformFloat(0.23f, 0.29f);
		preset.bandWidthCore = rng.uniformFloat(0.085f, 0.115f);
		preset.dustWidth = rng.uniformFloat(0.16f, 0.22f);
		preset.dustThresh = rng.uniformFloat(0.44f, 0.50f);
		preset.dustStrength = rng.uniformFloat(2.05f, 2.65f);
		preset.dustRimGain = rng.uniformFloat(0.012f, 0.022f);
		preset.zenithGlow = rng.uniformFloat(0.030f, 0.052f);
		preset.zenithCol = gen_model::skybox::noise::mulColor(gen_model::skybox::noise::rotateHueRgb(pal.filament, hueBand), 0.68f);
		preset.voidMid = gen_model::skybox::noise::mulColor(pal.voidMid, 0.60f);
		preset.poleUpTint = gen_model::skybox::noise::mulColor(gen_model::skybox::noise::rotateHueRgb(pal.poleUp, hueBand), 0.72f);
		preset.poleDnTint = gen_model::skybox::noise::mulColor(pal.poleDn, 0.60f);
		preset.cobaltCol = gen_model::skybox::noise::rotateHueRgb(pal.bandDeep, hueBand);
		preset.tealCol = gen_model::skybox::noise::rotateHueRgb(pal.bandMid, hueBand);
		preset.cyanFilament = gen_model::skybox::noise::rotateHueRgb(pal.filament, hueBand);
		preset.amberDir = heroDir;
		preset.amberPower = rng.uniformFloat(2.9f, 3.8f);
		preset.amberTightPower = rng.uniformFloat(10.5f, 13.8f);
		preset.amberCol = gen_model::skybox::noise::rotateHueRgb(pal.heroMid, hueHero);
		preset.goldCoreCol = gen_model::skybox::noise::rotateHueRgb(pal.heroCore, hueHero);
		preset.tealDir = tealDir;
		preset.tealPower = rng.uniformFloat(1.6f, 2.3f);
		preset.voidDir = voidDir;
		preset.voidDepth = rng.uniformFloat(0.48f, 0.64f);
		preset.secDir = secDir;
		preset.secPower = rng.uniformFloat(2.6f, 3.8f);
		preset.secCol = gen_model::skybox::noise::rotateHueRgb(pal.secCol, hueBand);
	}

	void populatePresetCollections(
		gen_model::skybox::Preset& preset,
		gen_model::skybox::noise::SeedRng& rng,
		const gen_model::skybox::PaletteFamily& pal,
		gen_model::gen_types::Point3 heroDir,
		gen_model::gen_types::Point3 tealDir,
		gen_model::gen_types::Point3 voidDir,
		gen_model::gen_types::Point3 secDir,
		float hueHero,
		float hueBand
	) {
		preset.extraLobes = buildExtraLobes(rng, pal, voidDir, secDir, tealDir, hueHero, hueBand);
		preset.fillerClouds = buildFillerClouds(rng, pal, hueHero, hueBand);
		preset.dustTint = gen_model::skybox::noise::rotateHueRgb(pal.dustTint, hueHero * 0.5f);
		preset.starsDust = rng.uniformInt(92000, 114000);
		preset.starsMid = rng.uniformInt(11000, 14500);
		preset.starsBright = rng.uniformInt(260, 350);
		const auto driftIdx = rng.choiceWithoutReplacement(5, 2);
		preset.driftTints = {
			DRIFT_PALETTE[static_cast<std::size_t>(driftIdx[0])],
			DRIFT_PALETTE[static_cast<std::size_t>(driftIdx[1])]
		};
		const std::array<HostCloud, 3> hosts = {{{heroDir, preset.amberCol}, {tealDir, preset.tealCol}, {secDir, preset.secCol}}};
		preset.colorPockets = buildColorPockets(rng, hosts);
	}
}

const std::array<gen_model::skybox::PaletteFamily, 10>& gen_model::skybox::paletteFamilies() {
	return PALETTES;
}

const char* gen_model::skybox::archetypeName(Archetype archetype) {
	switch (archetype) {
		case Archetype::MilkyWay: return "milky_way";
		case Archetype::NebulaPillars: return "nebula_pillars";
		case Archetype::SupernovaShell: return "supernova_shell";
		case Archetype::BlackHole: return "black_hole";
	}
	return "milky_way";
}

std::optional<gen_model::skybox::Archetype> gen_model::skybox::parseArchetype(const std::string& name) {
	if (name == "milky_way") return Archetype::MilkyWay;
	if (name == "nebula_pillars") return Archetype::NebulaPillars;
	if (name == "supernova_shell") return Archetype::SupernovaShell;
	if (name == "black_hole") return Archetype::BlackHole;
	return std::nullopt;
}

gen_model::skybox::Preset gen_model::skybox::buildPreset(
	std::uint32_t seed,
	std::optional<int> paletteIndex,
	std::optional<Archetype> archetype
) {
	noise::SeedRng rng(seed);
	const int palCount = static_cast<int>(PALETTES.size());
	const int palIdx = paletteIndex.has_value()
		? (((*paletteIndex % palCount) + palCount) % palCount)
		: rng.uniformInt(0, palCount);
	const PaletteFamily& pal = PALETTES[static_cast<std::size_t>(palIdx)];
	const Archetype chosenArch = archetype.has_value()
		? *archetype
		: static_cast<Archetype>(rng.uniformInt(0, 4));
	const float hueHero = rng.uniformFloat(-0.14f, 0.14f);
	const float hueBand = rng.uniformFloat(-0.12f, 0.12f);
	const float twoPi = 2.0f * std::numbers::pi_v<float>;
	const float tiltRad = rng.uniformFloat(17.0f, 36.0f) * (std::numbers::pi_v<float> / 180.0f);
	const float tiltAz = rng.uniformFloat(0.0f, twoPi);
	const gen_types::Point3 galNormal = noise::normalizeVec({
		std::sin(tiltRad) * std::cos(tiltAz), std::cos(tiltRad), std::sin(tiltRad) * std::sin(tiltAz)
	});
	const auto basis = noise::makeBasis(galNormal);
	const float heroAz = rng.uniformFloat(0.0f, twoPi);
	const float heroLat = rng.uniformFloat(-0.14f, 0.14f);
	gen_types::Point3 heroDir = noise::normalizeVec(
		(basis.u * std::cos(heroAz) + basis.v * std::sin(heroAz)) * std::cos(heroLat) + galNormal * std::sin(heroLat)
	);
	const float flankSign = (rng.uniform01() < 0.5) ? 1.0f : -1.0f;
	const float flankAz = heroAz + rng.uniformFloat(1.15f, 1.85f) * flankSign;
	const float flankLat = rng.uniformFloat(-0.22f, 0.28f);
	const gen_types::Point3 tealDir = noise::normalizeVec(
		(basis.u * std::cos(flankAz) + basis.v * std::sin(flankAz)) * std::cos(flankLat) + galNormal * std::sin(flankLat)
	);
	gen_types::Point3 voidDir = noise::normalizeVec(heroDir * -1.0f + noise::randomUnitVec(rng) * 0.22f);
	const float secSign = (flankAz > heroAz) ? -1.0f : 1.0f;
	const float secAz = heroAz + std::numbers::pi_v<float> + rng.uniformFloat(0.95f, 1.55f) * secSign;
	const gen_types::Point3 secDir = noise::normalizeVec(
		(basis.u * std::cos(secAz) + basis.v * std::sin(secAz)) * 0.75f + galNormal * 0.45f
	);

	Preset preset;
	preset.seed = seed;
	preset.paletteName = pal.name;
	preset.archetype = chosenArch;
	preset.exposure = rng.uniformFloat(0.88f, 0.98f);
	preset.contrast = rng.uniformFloat(1.54f, 1.66f);
	preset.galNormal = galNormal;
	preset.galaxies.push_back(buildHeroGalaxy(rng, pal, galNormal, voidDir, hueHero, hueBand));
	applyArchetypeFeature(preset, rng, pal, basis, galNormal, heroDir, voidDir, hueHero, hueBand);
	populatePresetFields(preset, rng, pal, heroDir, tealDir, voidDir, secDir, hueHero, hueBand);
	populatePresetCollections(preset, rng, pal, heroDir, tealDir, voidDir, secDir, hueHero, hueBand);
	return preset;
}
