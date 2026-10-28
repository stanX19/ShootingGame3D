#ifndef COMPONENTS_LIFETIME_HPP
#define COMPONENTS_LIFETIME_HPP

#include "includes.hpp"
#include "geometry/bbox.hpp"

namespace lifetime {

	struct Lifespan {
		float value;
	};

	struct DisappearBound {
		Vector3 start;
		Vector3 end;

		DisappearBound() = default;
		DisappearBound(Vector3 s, Vector3 e) : start(s), end(e) {}
		explicit DisappearBound(const geometry::BBox &box) : start(box.min), end(box.max) {}
	};

} // namespace lifetime

#endif // COMPONENTS_LIFETIME_HPP
