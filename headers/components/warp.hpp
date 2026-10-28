#ifndef COMPONENTS_WARP_HPP
#define COMPONENTS_WARP_HPP

#include "includes.hpp"
#include "components/faction.hpp"
#include "geometry/bbox.hpp"

namespace warp {

	struct Warp {
		Vector3 destination = {0.0f, 0.0f, 0.0f};
		Vector3 direction = {0.0f, 0.0f, 1.0f};
		float maxSpeed = 3500.0f;
		float accelTime = 1.0f;
		float cruiseSpeed = 30.0f;

		Warp() = default;
		explicit Warp(
			Vector3 dest,
			Vector3 dir = {0.0f, 0.0f, 1.0f},
			float maxSpd = 3500.0f,
			float accelT = 1.0f,
			float cruiseSpd = 30.0f
		) : destination(dest),
			direction(dir),
			maxSpeed(maxSpd),
			accelTime(accelT),
			cruiseSpeed(cruiseSpd) {}
	};

	struct WarpStaging {
		geometry::BBox stagingBounds;
		geometry::BBox destinationBounds;
		float launchSpeed = 20.0f;
		float safeDistance = 70.0f;

		WarpStaging() = default;
		WarpStaging(
			geometry::BBox staging,
			geometry::BBox dest,
			float speed = 20.0f,
			float safeDist = 70.0f
		) : stagingBounds(staging),
			destinationBounds(dest),
			launchSpeed(speed),
			safeDistance(safeDist) {}
	};

} // namespace warp

#endif // COMPONENTS_WARP_HPP
