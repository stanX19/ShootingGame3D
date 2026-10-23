#include "asteroid_station_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

gen_model::gen_types::Point2 gen_model::asteroid::station::detail::atlasUv(
	const Surface surface, const gen_types::Point2 point
) {
	if (surface == Surface::Rock)
		return {0.002f + 0.996f * point.x, 0.998f - 0.496f * point.y};
	const float band = static_cast<float>(static_cast<int>(surface) - 1);
	return {band * 0.2f + 0.012f + 0.176f * point.x, 0.488f - 0.476f * point.y};
}

void gen_model::asteroid::station::detail::MeshBuilder::addTriangle(
	std::array<gen_types::Point3, 3> points,
	std::array<gen_types::Point2, 3> uvs,
	const gen_types::Point3 outward
) {
	gen_types::Point3 normal = gen_types::cross(points[1] - points[0], points[2] - points[0]);
	if (gen_types::dot(normal, normal) < 0.000000000001f)
		throw std::invalid_argument("Station geometry contains a degenerate triangle");
	if (gen_types::dot(normal, outward) < 0.0f) {
		std::swap(points[1], points[2]);
		std::swap(uvs[1], uvs[2]);
		normal = normal * -1.0f;
	}
	normal = gen_types::normalize(normal);
	const int offset = static_cast<int>(m_mesh.positions.size());
	for (int corner = 0; corner < 3; ++corner) {
		m_mesh.positions.push_back(points[corner]);
		m_mesh.texcoords.push_back(uvs[corner]);
		m_mesh.normals.push_back(normal);
	}
	const std::array<int, 3> indices{offset, offset + 1, offset + 2};
	m_mesh.triangles.push_back({indices, indices, indices});
}

void gen_model::asteroid::station::detail::MeshBuilder::addQuad(
	const std::array<gen_types::Point3, 4>& points,
	const gen_types::Point3 outward, const Surface surface,
	const gen_types::Point2 uvMin, const gen_types::Point2 uvMax
) {
	const std::array<gen_types::Point2, 4> uv{
		atlasUv(surface, uvMin), atlasUv(surface, {uvMax.x, uvMin.y}),
		atlasUv(surface, uvMax), atlasUv(surface, {uvMin.x, uvMax.y})
	};
	addTriangle({points[0], points[1], points[2]}, {uv[0], uv[1], uv[2]}, outward);
	addTriangle({points[0], points[2], points[3]}, {uv[0], uv[2], uv[3]}, outward);
}

static gen_model::gen_types::Point3 beamSide(const gen_model::gen_types::Point3 axis) {
	const gen_model::gen_types::Point3 reference = std::abs(axis.y) < 0.85f
		? gen_model::gen_types::Point3{0.0f, 1.0f, 0.0f}
		: gen_model::gen_types::Point3{1.0f, 0.0f, 0.0f};
	return gen_model::gen_types::normalize(gen_model::gen_types::cross(axis, reference));
}

void gen_model::asteroid::station::detail::MeshBuilder::addBeam(
	const gen_types::Point3 start, const gen_types::Point3 end,
	const float width, const float height, const Surface surface
) {
	const gen_types::Point3 axis = gen_types::normalize(end - start);
	const gen_types::Point3 side = beamSide(axis) * (width * 0.5f);
	const gen_types::Point3 up = gen_types::cross(axis, gen_types::normalize(side)) * (height * 0.5f);
	const std::array<gen_types::Point3, 4> first{
		start - side - up, start + side - up, start + side + up, start - side + up
	};
	const std::array<gen_types::Point3, 4> last{
		end - side - up, end + side - up, end + side + up, end - side + up
	};
	addQuad(first, axis * -1.0f, surface);
	addQuad(last, axis, surface);
	for (int index = 0; index < 4; ++index) {
		const int next = (index + 1) % 4;
		const gen_types::Point3 outward = (first[index] + first[next]) * 0.5f - start;
		addQuad({first[index], first[next], last[next], last[index]}, outward, surface);
	}
}

void gen_model::asteroid::station::detail::MeshBuilder::addBox(
	const gen_types::Point3 center, const gen_types::Point3 size, const Surface surface
) {
	const gen_types::Point3 offset{0.0f, 0.0f, size.z * 0.5f};
	addBeam(center - offset, center + offset, size.x, size.y, surface);
}

void gen_model::asteroid::station::detail::MeshBuilder::addCylinder(
	const gen_types::Point3 start, const gen_types::Point3 end,
	const float radius, const Surface surface
) {
	constexpr int SEGMENTS = 12;
	constexpr float TAU = 6.28318530718f;
	const gen_types::Point3 axis = gen_types::normalize(end - start);
	const gen_types::Point3 side = beamSide(axis);
	const gen_types::Point3 up = gen_types::cross(axis, side);
	for (int index = 0; index < SEGMENTS; ++index) {
		const float angle = TAU * static_cast<float>(index) / SEGMENTS;
		const float nextAngle = TAU * static_cast<float>(index + 1) / SEGMENTS;
		const gen_types::Point3 radial = (side * std::cos(angle) + up * std::sin(angle)) * radius;
		const gen_types::Point3 nextRadial = (side * std::cos(nextAngle) + up * std::sin(nextAngle)) * radius;
		addQuad({start + radial, start + nextRadial, end + nextRadial, end + radial}, radial + nextRadial, surface);
		const gen_types::Point2 centerUv = atlasUv(surface, {0.5f, 0.5f});
		const gen_types::Point2 firstUv = atlasUv(surface, {0.5f + 0.45f * std::cos(angle), 0.5f + 0.45f * std::sin(angle)});
		const gen_types::Point2 lastUv = atlasUv(surface, {0.5f + 0.45f * std::cos(nextAngle), 0.5f + 0.45f * std::sin(nextAngle)});
		addTriangle({start, start + radial, start + nextRadial}, {centerUv, firstUv, lastUv}, axis * -1.0f);
		addTriangle({end, end + radial, end + nextRadial}, {centerUv, firstUv, lastUv}, axis);
	}
}

gen_model::gen_types::MeshData gen_model::asteroid::station::detail::MeshBuilder::finish() {
	return std::move(m_mesh);
}
