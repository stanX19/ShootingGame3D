#ifndef GEN_MODEL_ASTEROID_RING_HPP
#define GEN_MODEL_ASTEROID_RING_HPP

#include "asteroid_generator.hpp"

namespace gen_model::asteroid::ring {

	gen_model::asteroid::Settings settings();

	gen_model::gen_types::AssetData generate();

} // namespace gen_model::asteroid::ring

#endif // GEN_MODEL_ASTEROID_RING_HPP
