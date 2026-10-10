#ifndef GEN_MODEL_EXPLOSION_GENERATOR_HPP
#define GEN_MODEL_EXPLOSION_GENERATOR_HPP

#include "gen_types.hpp"

namespace gen_model::explosion {

	struct Settings {
		int rings = 8;
		int slices = 10;
		uint32_t seed = 42u;
		int subSphereCount = 12;
		float coreRadius = 1.0f;
		float minSubRadius = 0.25f;
		float maxSubRadius = 0.50f;
		float minScatterOffset = 0.40f;
		float maxScatterOffset = 0.75f;
	};

	gen_types::AssetData generate(const Settings &settings = Settings{});

} // namespace gen_model::explosion

#endif // GEN_MODEL_EXPLOSION_GENERATOR_HPP
