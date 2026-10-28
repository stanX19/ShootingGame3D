#pragma once

#include "includes.hpp"
#include "geometry/bbox.hpp"

namespace utils::geometry {

	struct BBoxSilhouetteEdge {
		Vector3 start{0.0f, 0.0f, 0.0f};
		Vector3 end{0.0f, 0.0f, 0.0f};
	};

	struct BBoxAimIntersection {
		bool isInside{false};
		float angleToEdgeDeg{0.0f};
		Vector3 clampedDirection{0.0f, 0.0f, 1.0f};
		Vector3 closestEdgeStart{0.0f, 0.0f, 0.0f};
		Vector3 closestEdgeEnd{0.0f, 0.0f, 0.0f};
	};

	BBoxAimIntersection calculateBBoxAimIntersection(
		const Vector3 &shipPosition,
		const Vector3 &shipForward,
		const ::geometry::BBox &destinationBounds
	);

	BBoxAimIntersection calculateBBoxAimIntersection(
		const Vector3 &shipPosition,
		const Vector3 &shipForward,
		const BoundingBox &destinationBounds
	);

} // namespace utils::geometry
