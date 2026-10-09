#ifndef GEN_MODEL_EXPLOSION_GENERATOR_HPP
#define GEN_MODEL_EXPLOSION_GENERATOR_HPP

#include "gen_types.hpp"

namespace gen_model::explosion {

	struct Settings {
		int rings = 8;
		int slices = 10;
		uint32_t seed = 42u;
		int subSphereCount = 12;
		float coreRadius = 0.70f;
		float minSubRadius = 0.22f;
		float maxSubRadius = 0.48f;
		float minScatterOffset = 0.25f;
		float maxScatterOffset = 0.55f;
	};

	gen_types::AssetData generate(const Settings &settings = Settings{});

} // namespace gen_model::explosion

#endif // GEN_MODEL_EXPLOSION_GENERATOR_HPP
