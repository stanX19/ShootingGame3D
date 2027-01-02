#pragma once

#include "skybox_palettes.hpp"

#include <vector>

namespace gen_model::skybox {

	struct SchwarzschildLut {
		std::vector<float> xGrid;
		std::vector<float> deltaGrid;
		float alphaCrit = 0.0f;
	};

	noise::Color3 evalSpiralGalaxyPixel(
		gen_types::Point3 dir,
		const GalaxySpec& galaxy,
		const noise::Basis& basis,
		float wisps,
		float fine,
		float micro
	);

	noise::Color3 evalSupernovaRemnantPixel(
		gen_types::Point3 dir,
		const SupernovaSpec& supernova,
		float broad,
		float wisps,
		float laceInput
	);

	SchwarzschildLut buildSchwarzschildLut(float camDistance, float xMax = 7.0f, int sampleCount = 4096);

	void applyGravitationalLens(
		std::vector<noise::Color3>& canvas,
		int width,
		int height,
		const BlackHoleSpec& blackHole
	);

} // namespace gen_model::skybox
