#pragma once

#include "skybox_noise.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gen_model::skybox {

	enum class Archetype {
		MilkyWay,
		NebulaPillars,
		SupernovaShell,
		BlackHole
	};

	struct PaletteFamily {
		const char* name;
		noise::Color3 voidMid;
		noise::Color3 poleUp;
		noise::Color3 poleDn;
		noise::Color3 bandDeep;
		noise::Color3 bandMid;
		noise::Color3 filament;
		noise::Color3 heroMid;
		noise::Color3 heroCore;
		noise::Color3 secCol;
		noise::Color3 dustTint;
		noise::Color3 galArm;
		noise::Color3 galCore;
	};

	struct ColorLobe {
		gen_types::Point3 dir{};
		float power = 1.0f;
		noise::Color3 col{};
	};

	struct GalaxySpec {
		gen_types::Point3 dir{};
		gen_types::Point3 tilt{};
		float roll = 0.0f;
		float radius = 0.3f;
		float ellipticity = 0.6f;
		float armCount = 2.0f;
		float falloff = 3.0f;
		float bulgeWeight = 50.0f;
		noise::Color3 armCol{};
		noise::Color3 coreCol{};
		float twist = 8.0f;
	};

	struct BlackHoleSpec {
		gen_types::Point3 dir{};
		float shadowRadius = 0.036f;
		float lensDistance = 13.5f;
		float lensFadeIn = 4.4f;
		float lensFadeOut = 6.8f;
		float photonGlint = 0.06f;
	};

	struct SupernovaSpec {
		gen_types::Point3 dir{};
		float radius = 0.5f;
		float shellWidth = 0.07f;
		gen_types::Point3 biasDir{};
		noise::Color3 colInner{};
		noise::Color3 colOuter{};
		noise::Color3 colCore{};
	};

	struct Preset {
		std::uint32_t seed = 0;
		std::string paletteName;
		Archetype archetype = Archetype::MilkyWay;
		float exposure = 0.92f;
		float contrast = 1.60f;
		gen_types::Point3 galNormal{};
		float warp = 0.13f;
		float bandWarp = 0.25f;
		float bandWidthWide = 0.26f;
		float bandWidthCore = 0.10f;
		float dustWidth = 0.19f;
		float dustThresh = 0.47f;
		float dustStrength = 2.35f;
		float dustRimGain = 0.017f;
		float zenithGlow = 0.04f;
		noise::Color3 zenithCol{};
		noise::Color3 voidMid{};
		noise::Color3 poleUpTint{};
		noise::Color3 poleDnTint{};
		noise::Color3 cobaltCol{};
		noise::Color3 tealCol{};
		noise::Color3 cyanFilament{};
		gen_types::Point3 amberDir{};
		float amberPower = 3.3f;
		float amberTightPower = 12.0f;
		noise::Color3 amberCol{};
		noise::Color3 goldCoreCol{};
		gen_types::Point3 tealDir{};
		float tealPower = 2.0f;
		gen_types::Point3 voidDir{};
		float voidDepth = 0.56f;
		gen_types::Point3 secDir{};
		float secPower = 3.2f;
		noise::Color3 secCol{};
		std::vector<ColorLobe> extraLobes;
		std::vector<ColorLobe> fillerClouds;
		noise::Color3 dustTint{};
		int starsDust = 100000;
		int starsMid = 12500;
		int starsBright = 300;
		std::array<noise::Color3, 2> driftTints{};
		std::vector<ColorLobe> colorPockets;
		std::vector<GalaxySpec> galaxies;
		std::optional<BlackHoleSpec> blackHole;
		std::optional<SupernovaSpec> supernova;
	};

	const std::array<PaletteFamily, 10>& paletteFamilies();
	const char* archetypeName(Archetype archetype);
	std::optional<Archetype> parseArchetype(const std::string& name);
	Preset buildPreset(
		std::uint32_t seed,
		std::optional<int> paletteIndex = std::nullopt,
		std::optional<Archetype> archetype = std::nullopt
	);

} // namespace gen_model::skybox
