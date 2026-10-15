#include "asteroid_trench.hpp"

gen_model::asteroid::Settings gen_model::asteroid::trench::settings() {
	gen_model::asteroid::Settings result;
	result.seed = 5739;
	result.shape = gen_model::asteroid::Shape::Trench;
	result.latitudeSegments = 16;
	result.longitudeSegments = 24;
	result.minRadius = 0.8f;
	result.maxRadius = 1.0f;
	result.textureWidth = 2048;
	result.textureHeight = 1024;
	result.useMacroGeometry = true;
	result.macroCraters = {10, 0.12f, 0.22f, 0.030f, 0.060f, 0.020f, 0.045f};
	result.mediumCraters = {32, 0.050f, 0.10f, 0.018f, 0.040f, 0.012f, 0.028f};
	result.fineCraters = {72, 0.018f, 0.060f, 0.009f, 0.022f, 0.006f, 0.014f};
	result.broadFeatureStrength = 0.38f;
	result.ridgeFeatureStrength = 0.30f;
	result.grainFeatureStrength = 0.08f;
	result.normalMapStrength = 60.0f;
	result.macroFeatureFrequency = 0.48f;
	result.mediumFeatureFrequency = 4.8f;
	result.microFeatureFrequency = 48.0f;
	result.trenchDepth = 0.55f;
	return result;
}

gen_model::gen_types::AssetData gen_model::asteroid::trench::generate() {
	return gen_model::asteroid::generate(settings());
}
