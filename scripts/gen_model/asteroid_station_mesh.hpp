#pragma once

#include "gen_types.hpp"

#include <array>

namespace gen_model::asteroid::station::detail {
	enum class Surface {
		Rock,
		Structure,
		DarkMetal,
		OrangeLight,
		BlueLight,
		Hazard
	};

	gen_types::Point2 atlasUv(Surface surface, gen_types::Point2 point);

	class MeshBuilder {
	public:
		void addQuad(
			const std::array<gen_types::Point3, 4>& points,
			gen_types::Point3 outward,
			Surface surface,
			gen_types::Point2 uvMin = {0.0f, 0.0f},
			gen_types::Point2 uvMax = {1.0f, 1.0f}
		);
		void addBeam(
			gen_types::Point3 start, gen_types::Point3 end,
			float width, float height, Surface surface
		);
		void addBox(gen_types::Point3 center, gen_types::Point3 size, Surface surface);
		void addCylinder(
			gen_types::Point3 start, gen_types::Point3 end,
			float radius, Surface surface
		);
		gen_types::MeshData finish();

	private:
		void addTriangle(
			std::array<gen_types::Point3, 3> points,
			std::array<gen_types::Point2, 3> uvs,
			gen_types::Point3 outward
		);
		gen_types::MeshData m_mesh;
	};
}
