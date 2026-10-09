#ifndef GEN_MODEL_EXPLOSION_GENERATOR_HPP
#define GEN_MODEL_EXPLOSION_GENERATOR_HPP

#include "gen_types.hpp"

namespace gen_model::explosion {

	struct Settings {
		int rings = 8;
		int slices = 10;
		float coreRadius = 0.65f;
		float satelliteRadius = 0.38f;
		float satelliteOffset = 0.35f;
	};

	gen_types::AssetData generate(const Settings &settings = Settings{});

} // namespace gen_model::explosion

#endif // GEN_MODEL_EXPLOSION_GENERATOR_HPP
