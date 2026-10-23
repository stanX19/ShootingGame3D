#pragma once

#include "gen_types.hpp"

#include <array>
#include <cstdint>

namespace gen_model::asteroid::station {
	struct Settings {
		std::uint32_t seed;
		int textureWidth;
		int textureHeight;
	};

	struct Result {
		gen_types::AssetData asset;
		std::array<gen_types::Point3, 2> mainRoute;
		std::array<gen_types::Point3, 6> sideRoute;
		float mainClearance = 0.0f;
		float sideClearance = 0.0f;
	};

	Settings settings();
	Result generate(const Settings& settings);
	Result generate();
}
