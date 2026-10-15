#include "asteroid_ring.hpp"

gen_model::asteroid::Settings gen_model::asteroid::ring::settings() {
	gen_model::asteroid::Settings result;
	result.seed = 9182;
	result.shape = gen_model::asteroid::Shape::Ring;
	result.ringSegments = 24;
	result.tubeSegments = 15;
	result.minRadius = 0.8f;
	result.maxRadius = 1.0f;
	result.textureWidth = 2048;
	result.textureHeight = 1024;
	result.useMacroGeometry = true;
	result.macroCraters = {8, 0.08f, 0.16f, 0.025f, 0.050f, 0.015f, 0.035f};
	result.mediumCraters = {28, 0.040f, 0.09f, 0.015f, 0.035f, 0.010f, 0.025f};
	result.fineCraters = {64, 0.015f, 0.050f, 0.008f, 0.020f, 0.005f, 0.012f};
	result.broadFeatureStrength = 0.30f;
	result.ridgeFeatureStrength = 0.28f;
	result.grainFeatureStrength = 0.08f;
	result.normalMapStrength = 56.0f;
	result.macroFeatureFrequency = 0.48f;
	result.mediumFeatureFrequency = 4.8f;
	result.microFeatureFrequency = 48.0f;
	return result;
}

gen_model::gen_types::AssetData gen_model::asteroid::ring::generate() {
	return gen_model::asteroid::generate(settings());
}
