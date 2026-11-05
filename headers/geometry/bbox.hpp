#pragma once

#include "includes.hpp"
#include <algorithm>

namespace geometry {

	struct BBox {
		Vector3 min{0.0f, 0.0f, 0.0f};
		Vector3 max{0.0f, 0.0f, 0.0f};

		BBox() = default;
		BBox(Vector3 minVal, Vector3 maxVal)
			: min(minVal), max(maxVal) {}

		inline Vector3 getCenter() const {
			return (min + max) * 0.5f;
		}

		inline Vector3 getSize() const {
			return max - min;
		}

		inline Vector3 getHalfExtents() const {
			return getSize() * 0.5f;
		}

		inline bool contains(Vector3 point) const {
			return (point.x >= min.x && point.x <= max.x &&
			        point.y >= min.y && point.y <= max.y &&
			        point.z >= min.z && point.z <= max.z);
		}

		inline Vector3 clamp(Vector3 point) const {
			return Vector3{
				Clamp(point.x, min.x, max.x),
				Clamp(point.y, min.y, max.y),
				Clamp(point.z, min.z, max.z)
			};
		}

		inline BBox expanded(float margin) const {
			const Vector3 m{margin, margin, margin};
			return BBox{min - m, max + m};
		}

		inline BBox expanded(Vector3 margin) const {
			return BBox{min - margin, max + margin};
		}

		inline BoundingBox toRaylib() const {
			return BoundingBox{min, max};
		}

		static inline BBox fromRaylib(const BoundingBox &rb) {
			return BBox{rb.min, rb.max};
		}

		static inline BBox fromCenterSize(Vector3 center, Vector3 size) {
			const Vector3 half = size * 0.5f;
			return BBox{
				center - half,
				center + half
			};
		}

		static inline BBox fromCenterHalfExtents(Vector3 center, Vector3 halfExtents) {
			return BBox{
				center - halfExtents,
				center + halfExtents
			};
		}
	};

} // namespace geometry
