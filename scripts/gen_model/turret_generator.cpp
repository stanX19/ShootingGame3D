#include "turret_generator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
	typedef gen_model::gen_types::Point2 Point2;
	typedef gen_model::gen_types::Point3 Point3;
	typedef gen_model::gen_types::Triangle Triangle;
	typedef gen_model::gen_types::MeshData MeshData;
	typedef gen_model::gen_types::TextureData TextureData;
	typedef gen_model::turret::Archetype Archetype;
	typedef gen_model::turret::Settings Settings;
	typedef gen_model::turret::GenerationReport GenerationReport;

	struct UvRect {
		float u0 = 0.0f;
		float v0 = 0.0f;
		float u1 = 1.0f;
		float v1 = 1.0f;
	};

	struct Basis3 {
		Point3 u{1.0f, 0.0f, 0.0f};
		Point3 w{0.0f, 1.0f, 0.0f};
		Point3 d{0.0f, 0.0f, 1.0f};
	};

	struct RgbF {
		float r = 0.0f;
		float g = 0.0f;
		float b = 0.0f;
	};

	constexpr float ATLAS_STEP = 0.25f;
	constexpr float ATLAS_TILE_MARGIN = 0.07f;
	constexpr int PIVOT_SPHERE_RINGS = 26;
	constexpr int PIVOT_SPHERE_SECTORS = 36;
	constexpr int DEFAULT_TEX_SIZE = 1024;
	constexpr float MIN_AXIS_LENGTH = 1e-6f;
	constexpr float MIN_TRI_AREA_SQ = 1e-12f;
	constexpr float MAX_BEVEL_RATIO = 0.42f;
	constexpr float TAU = 2.0f * std::numbers::pi_v<float>;

	// Tier 3: Brushed Titanium (+35% vs player ship hull RGB 68/81/93)
	constexpr RgbF ALLOY_RGB{98.0f, 114.0f, 130.0f};
	constexpr float ALLOY_METAL = 0.90f;
	constexpr float ALLOY_ROUGH = 0.36f;
	constexpr RgbF FRAME_RGB{52.0f, 62.0f, 74.0f};
	constexpr float FRAME_METAL = 0.88f;
	constexpr float FRAME_ROUGH = 0.42f;
	constexpr RgbF CHROME_RGB{212.0f, 222.0f, 232.0f};
	constexpr float CHROME_METAL = 0.99f;
	constexpr float CHROME_ROUGH = 0.18f;
	constexpr RgbF ACCENT_RGB{196.0f, 140.0f, 72.0f};
	constexpr float ACCENT_METAL = 0.97f;
	constexpr float ACCENT_ROUGH = 0.28f;
	constexpr RgbF BARREL_RGB{108.0f, 122.0f, 138.0f};
	constexpr float BARREL_METAL = 0.95f;
	constexpr float BARREL_ROUGH = 0.30f;
	constexpr RgbF COPPER_RGB{178.0f, 98.0f, 52.0f};
	constexpr float COPPER_METAL = 0.97f;
	constexpr float COPPER_ROUGH = 0.30f;
	// Uncorrelated per-texel mineral grit (~80% of player ship hull roughness 0.522 / tilt 0.076)
	constexpr float GRIT_ROUGH_ARMOR = 0.14f;
	constexpr float GRIT_ROUGH_MACHINED = 0.10f;
	constexpr float GRIT_ROUGH_CHROME = 0.07f;
	constexpr float GRIT_SLOPE_ARMOR = 0.075f;
	constexpr float GRIT_SLOPE_MACHINED = 0.055f;
	constexpr float GRIT_SLOPE_CHROME = 0.025f;
	constexpr float GRIT_AO_ARMOR = 0.09f;
	constexpr std::uint32_t GRIT_VALUE_SEED = 8111u;
	constexpr std::uint32_t GRIT_SLOPE_X_SEED = 8219u;
	constexpr std::uint32_t GRIT_SLOPE_Y_SEED = 8317u;
	constexpr RgbF BORE_RGB{10.0f, 12.0f, 16.0f};
	constexpr RgbF KINETIC_GLOW{0.0f, 196.0f, 255.0f};
	constexpr RgbF LASER_GLOW{0.0f, 232.0f, 92.0f};
	constexpr RgbF MISSILE_GLOW{255.0f, 118.0f, 0.0f};

	constexpr UvRect makeTileRect(int col, int row) {
		const float rawU0 = static_cast<float>(col) * ATLAS_STEP;
		const float rawV0 = static_cast<float>(row) * ATLAS_STEP;
		const float pad = ATLAS_STEP * ATLAS_TILE_MARGIN;
		return UvRect{rawU0 + pad, rawV0 + pad, rawU0 + ATLAS_STEP - pad, rawV0 + ATLAS_STEP - pad};
	}

	constexpr UvRect UV_ALLOY = makeTileRect(0, 0);
	constexpr UvRect UV_FRAME = makeTileRect(1, 0);
	constexpr UvRect UV_CHROME = makeTileRect(2, 0);
	constexpr UvRect UV_ACCENT = makeTileRect(3, 0);
	constexpr UvRect UV_BARREL = makeTileRect(0, 1);
	constexpr UvRect UV_LOUVER = makeTileRect(1, 1);
	constexpr UvRect UV_BORE = makeTileRect(2, 1);
	constexpr UvRect UV_EMITTER = makeTileRect(3, 1);
	constexpr UvRect UV_OPTIC = makeTileRect(0, 2);
	constexpr UvRect UV_SPHERE_ALLOY = makeTileRect(1, 2);
	constexpr UvRect UV_SPHERE_CHROME = makeTileRect(2, 2);
	constexpr UvRect UV_SHROUD_PERF = makeTileRect(3, 2);
	constexpr UvRect UV_PANEL_DARK = makeTileRect(0, 3);
	constexpr UvRect UV_COPPER_RAW = makeTileRect(1, 3);

	float vectorLength(Point3 p) {
		return std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
	}

	Point3 safeNormalize(Point3 p, Point3 fallback) {
		const float len = vectorLength(p);
		if (len < MIN_AXIS_LENGTH) {
			return fallback;
		}
		return p * (1.0f / len);
	}

	Basis3 basisFromAxis(Point3 axis) {
		const Point3 d = safeNormalize(axis, Point3{0.0f, 0.0f, 1.0f});
		const Point3 helper = (std::abs(d.y) < 0.9f) ? Point3{0.0f, 1.0f, 0.0f} : Point3{1.0f, 0.0f, 0.0f};
		const Point3 u = safeNormalize(gen_model::gen_types::cross(d, helper), Point3{1.0f, 0.0f, 0.0f});
		const Point3 w = safeNormalize(gen_model::gen_types::cross(d, u), Point3{0.0f, 1.0f, 0.0f});
		return Basis3{u, w, d};
	}

	class MeshBuilder {
	public:
		MeshData mesh;

		int addVertex(Point3 pos, Point2 uv, Point3 norm) {
			const int index = static_cast<int>(mesh.positions.size());
			mesh.positions.push_back(pos);
			mesh.texcoords.push_back(uv);
			mesh.normals.push_back(safeNormalize(norm, Point3{0.0f, 1.0f, 0.0f}));
			return index;
		}

		void addTriangle(int i0, int i1, int i2) {
			const Point3 p0 = mesh.positions[i0];
			const Point3 p1 = mesh.positions[i1];
			const Point3 p2 = mesh.positions[i2];
			const Point3 faceN = gen_model::gen_types::cross(p1 - p0, p2 - p0);
			if (gen_model::gen_types::dot(faceN, faceN) < MIN_TRI_AREA_SQ) {
				return;
			}
			const Point3 avgN = mesh.normals[i0] + mesh.normals[i1] + mesh.normals[i2];
			if (gen_model::gen_types::dot(faceN, avgN) < 0.0f) {
				std::swap(i1, i2);
			}
			mesh.triangles.push_back(Triangle{
				std::array<int, 3>{i0, i1, i2},
				std::array<int, 3>{i0, i1, i2},
				std::array<int, 3>{i0, i1, i2}
			});
		}

		void addQuadFlatOut(Point3 p0, Point3 p1, Point3 p2, Point3 p3, UvRect uv, Point3 hint) {
			Point3 n = safeNormalize(gen_model::gen_types::cross(p1 - p0, p2 - p0), hint);
			if (gen_model::gen_types::dot(n, hint) < 0.0f) {
				std::swap(p1, p3);
				n = n * -1.0f;
			}
			const int i0 = addVertex(p0, Point2{uv.u0, uv.v0}, n);
			const int i1 = addVertex(p1, Point2{uv.u1, uv.v0}, n);
			const int i2 = addVertex(p2, Point2{uv.u1, uv.v1}, n);
			const int i3 = addVertex(p3, Point2{uv.u0, uv.v1}, n);
			addTriangle(i0, i1, i2);
			addTriangle(i0, i2, i3);
		}

		void addSmoothSphere(Point3 center, float radius, int rings, int sectors, UvRect uv) {
			if (rings < 3 || sectors < 3 || radius <= 0.0f) {
				return;
			}
			const int baseIndex = static_cast<int>(mesh.positions.size());
			for (int r = 0; r <= rings; ++r) {
				const float rf = static_cast<float>(r) / static_cast<float>(rings);
				const float phi = std::numbers::pi_v<float> * rf;
				const float sinP = std::sin(phi);
				const float cosP = std::cos(phi);
				const float v = uv.v0 + (uv.v1 - uv.v0) * rf;
				for (int s = 0; s <= sectors; ++s) {
					const float sf = static_cast<float>(s) / static_cast<float>(sectors);
					const float theta = TAU * sf;
					const float u = uv.u0 + (uv.u1 - uv.u0) * sf;
					const Point3 normal{sinP * std::sin(theta), cosP, sinP * std::cos(theta)};
					addVertex(center + normal * radius, Point2{u, v}, normal);
				}
			}
			for (int r = 0; r < rings; ++r) {
				for (int s = 0; s < sectors; ++s) {
					const int cur = baseIndex + r * (sectors + 1) + s;
					const int nxt = cur + (sectors + 1);
					if (r == 0) {
						addTriangle(cur, nxt, nxt + 1);
					} else if (r == rings - 1) {
						addTriangle(cur, nxt, cur + 1);
					} else {
						addTriangle(cur, nxt, cur + 1);
						addTriangle(cur + 1, nxt, nxt + 1);
					}
				}
			}
		}

		void addBeveledBox(
			Point3 center,
			Point3 half,
			float bevel,
			UvRect uv,
			Basis3 axes = Basis3{},
			UvRect bevelUv = UvRect{-1.0f, 0.0f, 0.0f, 0.0f}
		) {
			const float b = std::min({bevel, half.x * MAX_BEVEL_RATIO, half.y * MAX_BEVEL_RATIO, half.z * MAX_BEVEL_RATIO});
			const UvRect bUv = (bevelUv.u0 < 0.0f) ? uv : bevelUv;
			const float ix = half.x - b;
			const float iy = half.y - b;
			const float iz = half.z - b;

			const auto worldPt = [&](float lx, float ly, float lz) {
				return center + axes.u * lx + axes.w * ly + axes.d * lz;
			};
			const auto worldDir = [&](float lx, float ly, float lz) {
				return safeNormalize(axes.u * lx + axes.w * ly + axes.d * lz, axes.d);
			};

			if (b <= 1e-4f) {
				addQuadFlatOut(worldPt(-half.x, -half.y, half.z), worldPt(half.x, -half.y, half.z), worldPt(half.x, half.y, half.z), worldPt(-half.x, half.y, half.z), uv, axes.d);
				addQuadFlatOut(worldPt(half.x, -half.y, -half.z), worldPt(-half.x, -half.y, -half.z), worldPt(-half.x, half.y, -half.z), worldPt(half.x, half.y, -half.z), uv, axes.d * -1.0f);
				addQuadFlatOut(worldPt(-half.x, half.y, half.z), worldPt(half.x, half.y, half.z), worldPt(half.x, half.y, -half.z), worldPt(-half.x, half.y, -half.z), uv, axes.w);
				addQuadFlatOut(worldPt(-half.x, -half.y, -half.z), worldPt(half.x, -half.y, -half.z), worldPt(half.x, -half.y, half.z), worldPt(-half.x, -half.y, half.z), uv, axes.w * -1.0f);
				addQuadFlatOut(worldPt(half.x, -half.y, half.z), worldPt(half.x, -half.y, -half.z), worldPt(half.x, half.y, -half.z), worldPt(half.x, half.y, half.z), uv, axes.u);
				addQuadFlatOut(worldPt(-half.x, -half.y, -half.z), worldPt(-half.x, -half.y, half.z), worldPt(-half.x, half.y, half.z), worldPt(-half.x, half.y, -half.z), uv, axes.u * -1.0f);
				return;
			}

			addQuadFlatOut(worldPt(-ix, -iy, half.z), worldPt(ix, -iy, half.z), worldPt(ix, iy, half.z), worldPt(-ix, iy, half.z), uv, worldDir(0.0f, 0.0f, 1.0f));
			addQuadFlatOut(worldPt(ix, -iy, -half.z), worldPt(-ix, -iy, -half.z), worldPt(-ix, iy, -half.z), worldPt(ix, iy, -half.z), uv, worldDir(0.0f, 0.0f, -1.0f));
			addQuadFlatOut(worldPt(-ix, half.y, iz), worldPt(ix, half.y, iz), worldPt(ix, half.y, -iz), worldPt(-ix, half.y, -iz), uv, worldDir(0.0f, 1.0f, 0.0f));
			addQuadFlatOut(worldPt(-ix, -half.y, -iz), worldPt(ix, -half.y, -iz), worldPt(ix, -half.y, iz), worldPt(-ix, -half.y, iz), uv, worldDir(0.0f, -1.0f, 0.0f));
			addQuadFlatOut(worldPt(half.x, -iy, iz), worldPt(half.x, -iy, -iz), worldPt(half.x, iy, -iz), worldPt(half.x, iy, iz), uv, worldDir(1.0f, 0.0f, 0.0f));
			addQuadFlatOut(worldPt(-half.x, -iy, -iz), worldPt(-half.x, -iy, iz), worldPt(-half.x, iy, iz), worldPt(-half.x, iy, -iz), uv, worldDir(-1.0f, 0.0f, 0.0f));

			for (const float sy : {-1.0f, 1.0f}) {
				for (const float sz : {-1.0f, 1.0f}) {
					addQuadFlatOut(worldPt(-ix, sy * half.y, sz * iz), worldPt(ix, sy * half.y, sz * iz), worldPt(ix, sy * iy, sz * half.z), worldPt(-ix, sy * iy, sz * half.z), bUv, worldDir(0.0f, sy, sz));
				}
			}
			for (const float sx : {-1.0f, 1.0f}) {
				for (const float sz : {-1.0f, 1.0f}) {
					addQuadFlatOut(worldPt(sx * half.x, -iy, sz * iz), worldPt(sx * half.x, iy, sz * iz), worldPt(sx * ix, iy, sz * half.z), worldPt(sx * ix, -iy, sz * half.z), bUv, worldDir(sx, 0.0f, sz));
				}
			}
			for (const float sx : {-1.0f, 1.0f}) {
				for (const float sy : {-1.0f, 1.0f}) {
					addQuadFlatOut(worldPt(sx * half.x, sy * iy, -iz), worldPt(sx * half.x, sy * iy, iz), worldPt(sx * ix, sy * half.y, iz), worldPt(sx * ix, sy * half.y, -iz), bUv, worldDir(sx, sy, 0.0f));
				}
			}

			const float cu = (bUv.u0 + bUv.u1) * 0.5f;
			const float cv = (bUv.v0 + bUv.v1) * 0.5f;
			for (const float sx : {-1.0f, 1.0f}) {
				for (const float sy : {-1.0f, 1.0f}) {
					for (const float sz : {-1.0f, 1.0f}) {
						Point3 p0 = worldPt(sx * half.x, sy * iy, sz * iz);
						Point3 p1 = worldPt(sx * ix, sy * half.y, sz * iz);
						Point3 p2 = worldPt(sx * ix, sy * iy, sz * half.z);
						const Point3 hint = worldDir(sx, sy, sz);
						Point3 n = safeNormalize(gen_model::gen_types::cross(p1 - p0, p2 - p0), hint);
						if (gen_model::gen_types::dot(n, hint) < 0.0f) {
							std::swap(p1, p2);
							n = n * -1.0f;
						}
						const int i0 = addVertex(p0, Point2{bUv.u0, bUv.v0}, n);
						const int i1 = addVertex(p1, Point2{bUv.u1, bUv.v0}, n);
						const int i2 = addVertex(p2, Point2{cu, cv}, n);
						addTriangle(i0, i1, i2);
					}
				}
			}
		}

		void addBoxBetween(
			Point3 p0,
			Point3 p1,
			float width,
			float height,
			float bevel,
			UvRect uv,
			Point3 upHint = Point3{0.0f, 1.0f, 0.0f},
			UvRect bevelUv = UvRect{-1.0f, 0.0f, 0.0f, 0.0f}
		) {
			const Point3 diff = p1 - p0;
			const float len = vectorLength(diff);
			if (len < 1e-5f) {
				return;
			}
			const Point3 az = diff * (1.0f / len);
			Point3 up = safeNormalize(upHint, Point3{0.0f, 1.0f, 0.0f});
			if (std::abs(gen_model::gen_types::dot(az, up)) > 0.94f) {
				up = Point3{1.0f, 0.0f, 0.0f};
			}
			const Point3 ax = safeNormalize(gen_model::gen_types::cross(up, az), Point3{1.0f, 0.0f, 0.0f});
			const Point3 ay = safeNormalize(gen_model::gen_types::cross(az, ax), Point3{0.0f, 1.0f, 0.0f});
			addBeveledBox((p0 + p1) * 0.5f, Point3{width * 0.5f, height * 0.5f, len * 0.5f}, bevel, uv, Basis3{ax, ay, az}, bevelUv);
		}

		void addTubeBetween(Point3 p0, Point3 p1, float r0, float r1, int segments, UvRect uv, bool cap0 = true, bool cap1 = true) {
			const Point3 axis = p1 - p0;
			const float len = vectorLength(axis);
			if (len < MIN_AXIS_LENGTH || segments < 3) {
				return;
			}
			const Basis3 b = basisFromAxis(axis);
			const float dr = r0 - r1;
			const float slopeLen = std::hypot(len, dr);
			const float nRadScale = len / slopeLen;
			const float nAxisScale = dr / slopeLen;

			std::vector<int> bot;
			std::vector<int> top;
			bot.reserve(static_cast<std::size_t>(segments + 1));
			top.reserve(static_cast<std::size_t>(segments + 1));
			for (int i = 0; i <= segments; ++i) {
				const float t = static_cast<float>(i) / static_cast<float>(segments);
				const float ang = TAU * t;
				const Point3 radial = b.u * std::cos(ang) + b.w * std::sin(ang);
				const Point3 norm = safeNormalize(radial * nRadScale + b.d * nAxisScale, radial);
				const float u = uv.u0 + (uv.u1 - uv.u0) * t;
				bot.push_back(addVertex(p0 + radial * r0, Point2{u, uv.v0}, norm));
				top.push_back(addVertex(p1 + radial * r1, Point2{u, uv.v1}, norm));
			}
			for (int i = 0; i < segments; ++i) {
				addTriangle(bot[i], bot[i + 1], top[i + 1]);
				addTriangle(bot[i], top[i + 1], top[i]);
			}
			addDiskCap(p0, b, r0, segments, uv, uv.v0, true, cap0);
			addDiskCap(p1, b, r1, segments, uv, uv.v1, false, cap1);
		}

		void addLathe(
			const std::vector<Point2>& profile,
			int segments,
			UvRect uv,
			Point3 origin = Point3{0.0f, 0.0f, 0.0f},
			Point3 axis = Point3{0.0f, 0.0f, 1.0f},
			bool capStart = false,
			bool capEnd = false
		) {
			if (profile.size() < 2 || segments < 3) {
				return;
			}
			const Basis3 b = basisFromAxis(axis);
			const float maxIdx = static_cast<float>(profile.size() - 1);
			for (std::size_t k = 0; k + 1 < profile.size(); ++k) {
				const float z0 = profile[k].x;
				const float r0 = profile[k].y;
				const float z1 = profile[k + 1].x;
				const float r1 = profile[k + 1].y;
				const float dz = z1 - z0;
				const float dr = r0 - r1;
				const float segLen = std::hypot(dz, dr);
				if (segLen < MIN_AXIS_LENGTH) {
					continue;
				}
				const float nr = dz / segLen;
				const float na = dr / segLen;
				const float tv0 = uv.v0 + (uv.v1 - uv.v0) * (static_cast<float>(k) / maxIdx);
				const float tv1 = uv.v0 + (uv.v1 - uv.v0) * (static_cast<float>(k + 1) / maxIdx);
				std::vector<int> ring0;
				std::vector<int> ring1;
				ring0.reserve(static_cast<std::size_t>(segments + 1));
				ring1.reserve(static_cast<std::size_t>(segments + 1));
				for (int i = 0; i <= segments; ++i) {
					const float t = static_cast<float>(i) / static_cast<float>(segments);
					const float ang = TAU * t;
					const Point3 radial = b.u * std::cos(ang) + b.w * std::sin(ang);
					const Point3 norm = safeNormalize(radial * nr + b.d * na, radial);
					const float tu = uv.u0 + (uv.u1 - uv.u0) * t;
					ring0.push_back(addVertex(origin + b.d * z0 + radial * r0, Point2{tu, tv0}, norm));
					ring1.push_back(addVertex(origin + b.d * z1 + radial * r1, Point2{tu, tv1}, norm));
				}
				for (int i = 0; i < segments; ++i) {
					addTriangle(ring0[i], ring0[i + 1], ring1[i + 1]);
					addTriangle(ring0[i], ring1[i + 1], ring1[i]);
				}
			}
			addDiskCap(origin + b.d * profile.front().x, b, profile.front().y, segments, uv, uv.v0, true, capStart);
			addDiskCap(origin + b.d * profile.back().x, b, profile.back().y, segments, uv, uv.v1, false, capEnd);
		}

		void addHollowRing(
			Point3 p0,
			Point3 p1,
			float rInner,
			float rOuter,
			int segments,
			UvRect uvOuter,
			UvRect uvInner,
			UvRect uvFace,
			float chamfer = 0.0f
		) {
			const Point3 axis = p1 - p0;
			const float len = vectorLength(axis);
			if (len < 1e-5f || segments < 3) {
				return;
			}
			const Point3 d = axis * (1.0f / len);
			const float ch = std::min({chamfer, len * 0.3f, (rOuter - rInner) * 0.35f});
			if (ch > 1e-4f) {
				const std::vector<Point2> prof = {
					{0.0f, rInner},
					{0.0f, rOuter - ch},
					{ch, rOuter},
					{len - ch, rOuter},
					{len, rOuter - ch},
					{len, rInner}
				};
				addLathe(prof, segments, uvOuter, p0, d);
			} else {
				addTubeBetween(p0, p1, rOuter, rOuter, segments, uvOuter, false, false);
				addAnnulus(p0, d * -1.0f, rInner, rOuter, segments, uvFace);
				addAnnulus(p1, d, rInner, rOuter, segments, uvFace);
			}
			const Basis3 b = basisFromAxis(d);
			std::vector<int> r0;
			std::vector<int> r1;
			r0.reserve(static_cast<std::size_t>(segments + 1));
			r1.reserve(static_cast<std::size_t>(segments + 1));
			for (int i = 0; i <= segments; ++i) {
				const float t = static_cast<float>(i) / static_cast<float>(segments);
				const float ang = TAU * t;
				const Point3 radial = b.u * std::cos(ang) + b.w * std::sin(ang);
				const float u = uvInner.u0 + (uvInner.u1 - uvInner.u0) * t;
				r0.push_back(addVertex(p0 + radial * rInner, Point2{u, uvInner.v0}, radial * -1.0f));
				r1.push_back(addVertex(p1 + radial * rInner, Point2{u, uvInner.v1}, radial * -1.0f));
			}
			for (int i = 0; i < segments; ++i) {
				addTriangle(r0[i], r1[i + 1], r0[i + 1]);
				addTriangle(r0[i], r1[i], r1[i + 1]);
			}
		}

		void addDeepBore(Point3 muzzle, Point3 axis, float rOuter, float rBore, float depth, int segments, UvRect uvRim, UvRect uvBore) {
			if (segments < 3 || rBore <= 0.0f || rBore >= rOuter || depth <= 0.0f) {
				return;
			}
			const Point3 d = safeNormalize(axis, Point3{0.0f, 0.0f, 1.0f});
			const float chR = rBore + (rOuter - rBore) * 0.25f;
			const Point3 chIn = muzzle - d * std::min(depth * 0.18f, (rOuter - rBore) * 0.35f);
			addAnnulus(muzzle, d, chR, rOuter, segments, uvRim);
			addTubeBetween(chIn, muzzle, rBore, chR, segments, uvRim, false, false);

			const Basis3 b = basisFromAxis(d);
			const Point3 back = muzzle - d * depth;
			std::vector<int> inF;
			std::vector<int> inB;
			inF.reserve(static_cast<std::size_t>(segments + 1));
			inB.reserve(static_cast<std::size_t>(segments + 1));
			for (int i = 0; i <= segments; ++i) {
				const float t = static_cast<float>(i) / static_cast<float>(segments);
				const float ang = TAU * t;
				const Point3 radial = b.u * std::cos(ang) + b.w * std::sin(ang);
				const float u = uvBore.u0 + (uvBore.u1 - uvBore.u0) * t;
				inF.push_back(addVertex(chIn + radial * rBore, Point2{u, uvBore.v0}, radial * -1.0f));
				inB.push_back(addVertex(back + radial * rBore, Point2{u, uvBore.v1}, radial * -1.0f));
			}
			for (int i = 0; i < segments; ++i) {
				addTriangle(inB[i], inF[i + 1], inB[i + 1]);
				addTriangle(inB[i], inF[i], inF[i + 1]);
			}
			addDiskCap(back, b, rBore, segments, uvBore, uvBore.v1, false, true);
		}

		void addTorus(Point3 center, Point3 axis, float majorR, float minorR, int majorSeg, int minorSeg, UvRect uv) {
			if (majorSeg < 4 || minorSeg < 4) {
				return;
			}
			const Basis3 b = basisFromAxis(axis);
			std::vector<std::vector<int>> rings;
			rings.reserve(static_cast<std::size_t>(majorSeg + 1));
			for (int i = 0; i <= majorSeg; ++i) {
				const float t = static_cast<float>(i) / static_cast<float>(majorSeg);
				const float phi = TAU * t;
				const Point3 radial = b.u * std::cos(phi) + b.w * std::sin(phi);
				const Point3 ringCenter = center + radial * majorR;
				const float tu = uv.u0 + (uv.u1 - uv.u0) * t;
				std::vector<int> row;
				row.reserve(static_cast<std::size_t>(minorSeg + 1));
				for (int j = 0; j <= minorSeg; ++j) {
					const float s = static_cast<float>(j) / static_cast<float>(minorSeg);
					const float theta = TAU * s;
					const Point3 n = safeNormalize(radial * std::cos(theta) + b.d * std::sin(theta), radial);
					const float tv = uv.v0 + (uv.v1 - uv.v0) * s;
					row.push_back(addVertex(ringCenter + n * minorR, Point2{tu, tv}, n));
				}
				rings.push_back(std::move(row));
			}
			for (int i = 0; i < majorSeg; ++i) {
				for (int j = 0; j < minorSeg; ++j) {
					addTriangle(rings[i][j], rings[i + 1][j], rings[i + 1][j + 1]);
					addTriangle(rings[i][j], rings[i + 1][j + 1], rings[i][j + 1]);
				}
			}
		}

		void addSweptFin(
			Point3 rootCenter,
			Point3 fwdAxis,
			Point3 outAxis,
			float rootLen,
			float tipLen,
			float span,
			float thickRoot,
			float thickTip,
			float sweepFwd,
			UvRect uv
		) {
			const Point3 fwd = safeNormalize(fwdAxis, Point3{0.0f, 0.0f, 1.0f});
			const Point3 rawOut = safeNormalize(outAxis, Point3{1.0f, 0.0f, 0.0f});
			const Point3 side = safeNormalize(gen_model::gen_types::cross(fwd, rawOut), Point3{0.0f, 1.0f, 0.0f});
			const Point3 out = safeNormalize(gen_model::gen_types::cross(side, fwd), rawOut);
			const float tr = thickRoot * 0.5f;
			const float tt = thickTip * 0.5f;
			const float rl = rootLen * 0.5f;
			const float tl = tipLen * 0.5f;
			const Point3 tipCenter = rootCenter + out * span + fwd * sweepFwd;

			const Point3 rBl = rootCenter - fwd * rl - side * tr;
			const Point3 rFl = rootCenter + fwd * rl - side * tr;
			const Point3 rBr = rootCenter - fwd * rl + side * tr;
			const Point3 rFr = rootCenter + fwd * rl + side * tr;
			const Point3 tBl = tipCenter - fwd * tl - side * tt;
			const Point3 tFl = tipCenter + fwd * tl - side * tt;
			const Point3 tBr = tipCenter - fwd * tl + side * tt;
			const Point3 tFr = tipCenter + fwd * tl + side * tt;

			addQuadFlatOut(rFl, rBl, tBl, tFl, uv, side * -1.0f);
			addQuadFlatOut(rBr, rFr, tFr, tBr, uv, side);
			addQuadFlatOut(rFr, rFl, tFl, tFr, uv, fwd);
			addQuadFlatOut(rBl, rBr, tBr, tBl, uv, fwd * -1.0f);
			addQuadFlatOut(tFl, tBl, tBr, tFr, uv, out);
			addQuadFlatOut(rBl, rFl, rFr, rBr, uv, out * -1.0f);
		}

		void addEmitterOptic(
			Point3 center,
			Point3 normalDir,
			float radius,
			float bezelDepth,
			int segments,
			UvRect uvBezel,
			UvRect uvLens,
			UvRect uvGlow
		) {
			const Point3 d = safeNormalize(normalDir, Point3{0.0f, 0.0f, 1.0f});
			const float rIn = radius * 0.72f;
			addHollowRing(center - d * (bezelDepth * 0.35f), center + d * bezelDepth, rIn, radius, segments, uvBezel, uvGlow, uvBezel, radius * 0.14f);
			addTubeBetween(center + d * (bezelDepth * 0.25f), center + d * (bezelDepth * 0.78f), rIn * 0.99f, rIn * 0.86f, segments, uvGlow, false, false);

			const Basis3 b = basisFromAxis(d);
			const Point3 domeCenter = center + d * (bezelDepth * 0.15f);
			const float domeR = rIn * 0.88f;
			const float domeH = radius * 0.32f;
			constexpr int DOME_RINGS = 5;
			std::vector<std::vector<int>> grid;
			grid.reserve(static_cast<std::size_t>(DOME_RINGS + 1));
			for (int r = 0; r <= DOME_RINGS; ++r) {
				const float frac = static_cast<float>(r) / static_cast<float>(DOME_RINGS);
				const float phi = frac * std::numbers::pi_v<float> * 0.48f;
				const float radLen = std::sin(phi) * domeR;
				const float axLen = std::cos(phi) * domeH;
				std::vector<int> row;
				row.reserve(static_cast<std::size_t>(segments + 1));
				for (int s = 0; s <= segments; ++s) {
					const float ang = TAU * static_cast<float>(s) / static_cast<float>(segments);
					const float cosA = std::cos(ang);
					const float sinA = std::sin(ang);
					const Point3 radial = b.u * cosA + b.w * sinA;
					const Point3 n = safeNormalize(radial * (std::sin(phi) * 0.7f) + d * std::cos(phi), d);
					const float u = uvLens.u0 + (uvLens.u1 - uvLens.u0) * (0.5f + 0.45f * cosA * frac);
					const float v = uvLens.v0 + (uvLens.v1 - uvLens.v0) * (0.5f + 0.45f * sinA * frac);
					row.push_back(addVertex(domeCenter + d * axLen + radial * radLen, Point2{u, v}, n));
				}
				grid.push_back(std::move(row));
			}
			for (int r = 0; r < DOME_RINGS; ++r) {
				for (int s = 0; s < segments; ++s) {
					addTriangle(grid[r][s], grid[r + 1][s], grid[r + 1][s + 1]);
					addTriangle(grid[r][s], grid[r + 1][s + 1], grid[r][s + 1]);
				}
			}
		}

	private:
		void addAnnulus(Point3 center, Point3 normal, float rIn, float rOut, int segments, UvRect uv) {
			const Basis3 b = basisFromAxis(normal);
			std::vector<int> inner;
			std::vector<int> outer;
			inner.reserve(static_cast<std::size_t>(segments + 1));
			outer.reserve(static_cast<std::size_t>(segments + 1));
			for (int i = 0; i <= segments; ++i) {
				const float t = static_cast<float>(i) / static_cast<float>(segments);
				const float ang = TAU * t;
				const Point3 radial = b.u * std::cos(ang) + b.w * std::sin(ang);
				const float u = uv.u0 + (uv.u1 - uv.u0) * t;
				inner.push_back(addVertex(center + radial * rIn, Point2{u, uv.v0}, b.d));
				outer.push_back(addVertex(center + radial * rOut, Point2{u, uv.v1}, b.d));
			}
			for (int i = 0; i < segments; ++i) {
				addTriangle(inner[i], outer[i], outer[i + 1]);
				addTriangle(inner[i], outer[i + 1], inner[i + 1]);
			}
		}

		void addDiskCap(Point3 center, const Basis3& b, float radius, int segments, UvRect uv, float capV, bool flip, bool enabled) {
			if (!enabled || radius <= 1e-5f) {
				return;
			}
			const Point3 norm = flip ? (b.d * -1.0f) : b.d;
			const int cIdx = addVertex(center, Point2{(uv.u0 + uv.u1) * 0.5f, capV}, norm);
			std::vector<int> ring;
			ring.reserve(static_cast<std::size_t>(segments + 1));
			for (int i = 0; i <= segments; ++i) {
				const float t = static_cast<float>(i) / static_cast<float>(segments);
				const float ang = TAU * t;
				const Point3 radial = b.u * std::cos(ang) + b.w * std::sin(ang);
				ring.push_back(addVertex(center + radial * radius, Point2{uv.u0 + (uv.u1 - uv.u0) * t, capV}, norm));
			}
			for (int i = 0; i < segments; ++i) {
				if (flip) {
					addTriangle(cIdx, ring[i + 1], ring[i]);
				} else {
					addTriangle(cIdx, ring[i], ring[i + 1]);
				}
			}
		}
	};

	void buildPivotBallWithDetails(MeshBuilder& mb, float bRad) {
		mb.addSmoothSphere(Point3{0.0f, 0.0f, 0.0f}, bRad, PIVOT_SPHERE_RINGS, PIVOT_SPHERE_SECTORS, UV_SPHERE_ALLOY);

		for (const float sign : {-1.0f, 1.0f}) {
			mb.addTubeBetween(
				Point3{sign * 0.78f * bRad, 0.04f * bRad, -0.04f * bRad},
				Point3{sign * 1.12f * bRad, 0.04f * bRad, -0.04f * bRad},
				0.38f * bRad, 0.34f * bRad, 20, UV_FRAME
			);
			mb.addHollowRing(
				Point3{sign * 1.06f * bRad, 0.04f * bRad, -0.04f * bRad},
				Point3{sign * 1.18f * bRad, 0.04f * bRad, -0.04f * bRad},
				0.22f * bRad, 0.33f * bRad, 20, UV_ACCENT, UV_FRAME, UV_ACCENT, 0.025f * bRad
			);
			mb.addLathe(
				{{0.0f, 0.25f * bRad}, {0.08f * bRad, 0.25f * bRad}, {0.14f * bRad, 0.20f * bRad}, {0.15f * bRad, 0.12f * bRad}},
				20, UV_CHROME, Point3{sign * 1.16f * bRad, 0.04f * bRad, -0.04f * bRad}, Point3{sign, 0.0f, 0.0f}, false, true
			);
			mb.addHollowRing(
				Point3{sign * 1.24f * bRad, 0.04f * bRad, -0.04f * bRad},
				Point3{sign * 1.29f * bRad, 0.04f * bRad, -0.04f * bRad},
				0.13f * bRad, 0.175f * bRad, 18, UV_EMITTER, UV_FRAME, UV_EMITTER, 0.01f * bRad
			);
			mb.addBoxBetween(
				Point3{sign * 0.94f * bRad, 0.04f * bRad, -0.22f * bRad},
				Point3{sign * 0.76f * bRad, 0.08f * bRad, -1.16f * bRad},
				0.18f * bRad, 0.34f * bRad, 0.035f * bRad, UV_FRAME, Point3{0.0f, 1.0f, 0.0f}, UV_CHROME
			);
		}

		mb.addBeveledBox(Point3{0.0f, 0.08f * bRad, -1.26f * bRad}, Point3{0.58f * bRad, 0.44f * bRad, 0.56f * bRad}, 0.08f * bRad, UV_ALLOY, Basis3{}, UV_CHROME);
		mb.addBeveledBox(Point3{0.0f, -0.20f * bRad, -1.42f * bRad}, Point3{0.46f * bRad, 0.18f * bRad, 0.42f * bRad}, 0.045f * bRad, UV_PANEL_DARK, Basis3{}, UV_CHROME);
		for (const float sign : {-1.0f, 1.0f}) {
			mb.addBeveledBox(Point3{sign * 0.64f * bRad, 0.09f * bRad, -1.32f * bRad}, Point3{0.14f * bRad, 0.33f * bRad, 0.44f * bRad}, 0.04f * bRad, UV_FRAME, Basis3{}, UV_CHROME);
			mb.addBeveledBox(Point3{sign * 0.77f * bRad, 0.09f * bRad, -1.32f * bRad}, Point3{0.035f * bRad, 0.24f * bRad, 0.36f * bRad}, 0.01f * bRad, UV_LOUVER);
		}
		mb.addBeveledBox(Point3{0.0f, 0.54f * bRad, -1.30f * bRad}, Point3{0.36f * bRad, 0.07f * bRad, 0.36f * bRad}, 0.025f * bRad, UV_COPPER_RAW);
		mb.addBeveledBox(Point3{0.0f, 0.61f * bRad, -1.30f * bRad}, Point3{0.22f * bRad, 0.022f * bRad, 0.20f * bRad}, 0.008f * bRad, UV_EMITTER);
		for (const float sign : {-1.0f, 1.0f}) {
			mb.addLathe(
				{{0.0f, 0.22f * bRad}, {0.08f * bRad, 0.24f * bRad}, {0.30f * bRad, 0.20f * bRad}, {0.46f * bRad, 0.14f * bRad}},
				18, UV_FRAME, Point3{sign * 0.29f * bRad, 0.08f * bRad, -1.78f * bRad}, Point3{0.0f, 0.0f, -1.0f}
			);
			mb.addDeepBore(Point3{sign * 0.29f * bRad, 0.08f * bRad, -2.24f * bRad}, Point3{0.0f, 0.0f, -1.0f}, 0.14f * bRad, 0.095f * bRad, 0.26f * bRad, 18, UV_CHROME, UV_BORE);
		}
	}

	float addReceiverCollar(MeshBuilder& mb, float w, float h, float zStart, float zEnd) {
		const float midZ = 0.5f * (zStart + zEnd);
		const float halfZ = 0.5f * (zEnd - zStart);
		mb.addBeveledBox(Point3{0.0f, 0.04f, midZ}, Point3{w * 0.5f, h * 0.5f, halfZ}, 0.09f, UV_ALLOY, Basis3{}, UV_CHROME);
		mb.addBeveledBox(Point3{0.0f, h * 0.5f + 0.06f, midZ}, Point3{w * 0.28f, 0.055f, halfZ * 0.80f}, 0.02f, UV_PANEL_DARK);
		for (const float sign : {-1.0f, 1.0f}) {
			mb.addBeveledBox(Point3{sign * (w * 0.5f + 0.015f), 0.04f, midZ + 0.04f}, Point3{0.03f, h * 0.26f, halfZ * 0.65f}, 0.01f, UV_LOUVER);
		}
		return zEnd;
	}

	void finishReport(GenerationReport& report, float muzzleZ) {
		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildBasicShooter(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.24f, 0.94f, 0.70f, 1.64f);
		mb.addLathe({{0.0f, 0.66f}, {0.14f, 0.72f}, {0.34f, 0.68f}, {0.42f, 0.56f}}, 24, UV_FRAME, Point3{0.0f, 0.0f, recEnd - 0.05f});
		mb.addBeveledBox(Point3{0.0f, 0.0f, 2.74f}, Point3{0.54f, 0.48f, 0.80f}, 0.075f, UV_ALLOY, Basis3{}, UV_CHROME);
		mb.addBeveledBox(Point3{0.0f, 0.50f, 2.74f}, Point3{0.11f, 0.032f, 0.70f}, 0.01f, UV_EMITTER);
		mb.addBeveledBox(Point3{0.0f, -0.50f, 2.74f}, Point3{0.11f, 0.032f, 0.70f}, 0.01f, UV_COPPER_RAW);
		for (const float sign : {-1.0f, 1.0f}) {
			mb.addTubeBetween(Point3{sign * 0.68f, 0.0f, 1.56f}, Point3{sign * 0.68f, 0.0f, 3.24f}, 0.11f, 0.11f, 16, UV_CHROME, false, true);
			mb.addHollowRing(Point3{sign * 0.68f, 0.0f, 1.70f}, Point3{sign * 0.68f, 0.0f, 2.38f}, 0.10f, 0.155f, 16, UV_FRAME, UV_FRAME, UV_ACCENT, 0.018f);
			mb.addBoxBetween(Point3{sign * 0.50f, 0.0f, 3.16f}, Point3{sign * 0.70f, 0.0f, 3.16f}, 0.14f, 0.24f, 0.02f, UV_FRAME);
		}
		mb.addLathe({{0.0f, 0.42f}, {1.0f, 0.40f}, {1.05f, 0.44f}, {1.30f, 0.44f}, {1.35f, 0.39f}, {2.72f, 0.38f}}, 24, UV_BARREL, Point3{0.0f, 0.0f, 3.48f});
		mb.addHollowRing(Point3{0.0f, 0.0f, 4.50f}, Point3{0.0f, 0.0f, 4.78f}, 0.38f, 0.50f, 24, UV_ACCENT, UV_FRAME, UV_CHROME, 0.02f);
		mb.addLathe({{0.0f, 0.40f}, {0.08f, 0.58f}, {0.34f, 0.58f}, {0.38f, 0.48f}, {0.50f, 0.48f}, {0.54f, 0.56f}, {0.78f, 0.56f}, {0.82f, 0.52f}}, 24, UV_FRAME, Point3{0.0f, 0.0f, 6.14f});
		mb.addHollowRing(Point3{0.0f, 0.0f, 6.50f}, Point3{0.0f, 0.0f, 6.64f}, 0.48f, 0.56f, 24, UV_EMITTER, UV_FRAME, UV_CHROME, 0.012f);
		mb.addDeepBore(Point3{0.0f, 0.0f, 6.98f}, Point3{0.0f, 0.0f, 1.0f}, 0.52f, 0.29f, 0.90f, 24, UV_CHROME, UV_BORE);
		finishReport(report, 6.98f);
	}

	void buildHeavyMgRifle(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.18f, 0.92f, 0.70f, 1.80f);
		mb.addBoxBetween(Point3{-0.56f, 0.02f, 1.24f}, Point3{-0.98f, 0.02f, 1.24f}, 0.26f, 0.42f, 0.025f, UV_FRAME);
		mb.addTubeBetween(Point3{-1.26f, 0.02f, 1.24f}, Point3{-0.88f, 0.02f, 1.24f}, 0.50f, 0.50f, 24, UV_PANEL_DARK);
		mb.addHollowRing(Point3{-1.30f, 0.02f, 1.24f}, Point3{-1.20f, 0.02f, 1.24f}, 0.24f, 0.44f, 24, UV_ACCENT, UV_FRAME, UV_CHROME, 0.02f);
		mb.addBeveledBox(Point3{0.76f, 0.06f, 1.24f}, Point3{0.18f, 0.30f, 0.38f}, 0.035f, UV_ALLOY, Basis3{}, UV_CHROME);
		mb.addBeveledBox(Point3{0.95f, 0.06f, 1.24f}, Point3{0.025f, 0.16f, 0.26f}, 0.008f, UV_EMITTER);
		mb.addLathe({{0.0f, 0.72f}, {0.28f, 0.68f}, {0.32f, 0.72f}, {2.40f, 0.68f}, {2.68f, 0.60f}, {2.82f, 0.50f}}, 24, UV_SHROUD_PERF, Point3{0.0f, 0.0f, recEnd - 0.05f});
		for (const float rz : {2.20f, 3.05f, 3.90f}) {
			mb.addHollowRing(Point3{0.0f, 0.0f, rz}, Point3{0.0f, 0.0f, rz + 0.14f}, 0.67f, 0.75f, 24, UV_CHROME, UV_FRAME, UV_ACCENT, 0.02f);
		}
		mb.addBeveledBox(Point3{0.0f, 0.74f, 3.05f}, Point3{0.10f, 0.032f, 1.12f}, 0.01f, UV_EMITTER);
		mb.addBeveledBox(Point3{0.0f, -0.74f, 3.05f}, Point3{0.10f, 0.032f, 1.12f}, 0.01f, UV_COPPER_RAW);
		mb.addLathe({{0.0f, 0.38f}, {2.75f, 0.36f}}, 24, UV_BARREL, Point3{0.0f, 0.0f, 4.55f});
		mb.addLathe({{0.0f, 0.38f}, {0.06f, 0.54f}, {0.64f, 0.52f}}, 24, UV_FRAME, Point3{0.0f, 0.0f, 7.22f});
		mb.addHollowRing(Point3{0.0f, 0.0f, 7.46f}, Point3{0.0f, 0.0f, 7.58f}, 0.48f, 0.58f, 24, UV_EMITTER, UV_FRAME, UV_CHROME, 0.015f);
		mb.addDeepBore(Point3{0.0f, 0.0f, 7.86f}, Point3{0.0f, 0.0f, 1.0f}, 0.52f, 0.28f, 0.80f, 24, UV_CHROME, UV_BORE);
		finishReport(report, 7.86f);
	}

	void buildSniper(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.18f, 0.90f, 0.70f, 1.82f);
		for (const float sz : {1.10f, 1.62f}) {
			mb.addBoxBetween(Point3{0.0f, 0.48f, sz}, Point3{0.0f, 0.74f, sz}, 0.14f, 0.14f, 0.015f, UV_FRAME);
		}
		mb.addLathe({{0.0f, 0.15f}, {0.75f, 0.15f}, {0.95f, 0.20f}, {1.18f, 0.20f}}, 20, UV_FRAME, Point3{0.0f, 0.82f, 0.86f}, Point3{0.0f, 0.0f, 1.0f}, true);
		mb.addEmitterOptic(Point3{0.0f, 0.82f, 2.06f}, Point3{0.0f, 0.0f, 1.0f}, 0.175f, 0.06f, 18, UV_CHROME, UV_OPTIC, UV_EMITTER);
		mb.addLathe({{0.0f, 0.56f}, {0.45f, 0.50f}}, 22, UV_FRAME, Point3{0.0f, 0.0f, recEnd - 0.06f});
		constexpr float RAIL_START = 2.15f;
		constexpr float RAIL_END = 7.42f;
		constexpr float RAIL_MID = 0.5f * (RAIL_START + RAIL_END);
		constexpr float RAIL_HALF = 0.5f * (RAIL_END - RAIL_START);
		for (const float sy : {-1.0f, 1.0f}) {
			mb.addBeveledBox(Point3{0.0f, sy * 0.24f, RAIL_MID}, Point3{0.18f, 0.10f, RAIL_HALF}, 0.025f, UV_BARREL, Basis3{}, UV_CHROME);
		}
		mb.addBeveledBox(Point3{0.0f, 0.0f, RAIL_MID}, Point3{0.075f, 0.055f, RAIL_HALF - 0.15f}, 0.015f, UV_EMITTER);
		mb.addBeveledBox(Point3{0.0f, 0.37f, RAIL_MID}, Point3{0.06f, 0.03f, RAIL_HALF - 0.20f}, 0.008f, UV_CHROME);
		for (const float cz : {2.90f, 4.10f, 5.30f, 6.50f}) {
			mb.addBeveledBox(Point3{0.0f, 0.0f, cz}, Point3{0.30f, 0.38f, 0.14f}, 0.03f, UV_FRAME, Basis3{}, UV_CHROME);
			for (const float sx : {-1.0f, 1.0f}) {
				mb.addBeveledBox(Point3{sx * 0.33f, 0.0f, cz}, Point3{0.06f, 0.20f, 0.28f}, 0.018f, UV_COPPER_RAW);
			}
		}
		mb.addLathe({{0.0f, 0.42f}, {0.10f, 0.48f}, {0.62f, 0.46f}, {0.72f, 0.40f}}, 24, UV_FRAME, Point3{0.0f, 0.0f, 7.36f});
		mb.addHollowRing(Point3{0.0f, 0.0f, 7.58f}, Point3{0.0f, 0.0f, 7.72f}, 0.44f, 0.52f, 24, UV_EMITTER, UV_FRAME, UV_CHROME, 0.014f);
		mb.addDeepBore(Point3{0.0f, 0.0f, 8.10f}, Point3{0.0f, 0.0f, 1.0f}, 0.40f, 0.22f, 0.72f, 22, UV_CHROME, UV_BORE);
		finishReport(report, 8.10f);
	}

	void buildBurstSniper(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.24f, 0.96f, 0.70f, 1.84f);
		mb.addLathe({{0.0f, 0.58f}, {0.36f, 0.52f}}, 22, UV_FRAME, Point3{0.0f, 0.0f, recEnd - 0.04f});
		mb.addLathe({{0.0f, 0.24f}, {3.40f, 0.20f}}, 20, UV_COPPER_RAW, Point3{0.0f, 0.0f, 2.08f});
		mb.addTubeBetween(Point3{0.0f, 0.0f, 2.15f}, Point3{0.0f, 0.0f, 6.75f}, 0.11f, 0.11f, 16, UV_EMITTER);
		for (int k = 0; k < 4; ++k) {
			const float ang = static_cast<float>(k) * (std::numbers::pi_v<float> * 0.5f);
			const Point3 rad{std::cos(ang), std::sin(ang), 0.0f};
			mb.addBoxBetween(Point3{0.0f, 0.0f, 1.98f} + rad * 0.42f, Point3{0.0f, 0.0f, 6.86f} + rad * 0.42f, 0.16f, 0.12f, 0.024f, UV_BARREL, rad, UV_CHROME);
		}
		for (const float cz : {2.85f, 4.30f, 5.75f}) {
			mb.addHollowRing(Point3{0.0f, 0.0f, cz}, Point3{0.0f, 0.0f, cz + 0.22f}, 0.28f, 0.54f, 24, UV_FRAME, UV_CHROME, UV_ACCENT, 0.028f);
		}
		mb.addLathe({{0.0f, 0.50f}, {0.58f, 0.48f}, {0.64f, 0.44f}}, 24, UV_FRAME, Point3{0.0f, 0.0f, 6.82f});
		mb.addHollowRing(Point3{0.0f, 0.0f, 7.04f}, Point3{0.0f, 0.0f, 7.18f}, 0.46f, 0.55f, 24, UV_EMITTER, UV_FRAME, UV_CHROME, 0.015f);
		mb.addDeepBore(Point3{0.0f, 0.0f, 7.46f}, Point3{0.0f, 0.0f, 1.0f}, 0.44f, 0.26f, 0.65f, 22, UV_CHROME, UV_BORE);
		finishReport(report, 7.46f);
	}

	void buildMachineGun(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.22f, 0.92f, 0.70f, 1.78f);
		mb.addBoxBetween(Point3{-0.56f, 0.02f, 1.24f}, Point3{-0.96f, 0.02f, 1.24f}, 0.24f, 0.38f, 0.025f, UV_FRAME);
		mb.addTubeBetween(Point3{-1.26f, 0.02f, 1.24f}, Point3{-0.88f, 0.02f, 1.24f}, 0.48f, 0.48f, 24, UV_PANEL_DARK);
		mb.addHollowRing(Point3{-1.30f, 0.02f, 1.24f}, Point3{-1.20f, 0.02f, 1.24f}, 0.20f, 0.42f, 24, UV_ACCENT, UV_FRAME, UV_CHROME, 0.02f);
		constexpr float CLUSTER_R = 0.29f;
		mb.addTubeBetween(Point3{0.0f, 0.02f, recEnd - 0.06f}, Point3{0.0f, 0.02f, 6.72f}, 0.11f, 0.11f, 14, UV_FRAME);
		for (int k = 0; k < 6; ++k) {
			const float ang = static_cast<float>(k) * (std::numbers::pi_v<float> / 3.0f);
			const float ox = std::cos(ang) * CLUSTER_R;
			const float oy = 0.02f + std::sin(ang) * CLUSTER_R;
			mb.addTubeBetween(Point3{ox, oy, recEnd - 0.06f}, Point3{ox, oy, 6.66f}, 0.095f, 0.095f, 16, UV_BARREL, false, false);
			mb.addTubeBetween(Point3{ox, oy, 6.62f}, Point3{ox, oy, 7.06f}, 0.108f, 0.10f, 16, UV_FRAME, false, false);
			mb.addDeepBore(Point3{ox, oy, 7.08f}, Point3{0.0f, 0.0f, 1.0f}, 0.10f, 0.06f, 0.34f, 14, UV_CHROME, UV_BORE);
		}
		for (const float cz : {2.55f, 4.18f, 5.76f}) {
			mb.addHollowRing(Point3{0.0f, 0.02f, cz}, Point3{0.0f, 0.02f, cz + 0.24f}, 0.16f, 0.46f, 26, UV_PANEL_DARK, UV_FRAME, UV_CHROME, 0.03f);
		}
		mb.addHollowRing(Point3{0.0f, 0.02f, 6.32f}, Point3{0.0f, 0.02f, 6.62f}, 0.34f, 0.48f, 26, UV_ACCENT, UV_FRAME, UV_CHROME, 0.025f);
		mb.addHollowRing(Point3{0.0f, 0.02f, 6.44f}, Point3{0.0f, 0.02f, 6.50f}, 0.46f, 0.505f, 26, UV_EMITTER, UV_FRAME, UV_EMITTER, 0.008f);
		finishReport(report, 7.08f);
	}

	void buildShotgun(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.34f, 0.92f, 0.70f, 1.70f);
		mb.addLathe({{0.0f, 0.62f}, {0.85f, 0.60f}, {0.94f, 0.52f}, {2.28f, 0.51f}}, 26, UV_SHROUD_PERF, Point3{0.0f, 0.04f, recEnd - 0.05f});
		mb.addBeveledBox(Point3{0.0f, 0.63f, 2.72f}, Point3{0.28f, 0.055f, 0.88f}, 0.02f, UV_PANEL_DARK, Basis3{}, UV_CHROME);
		mb.addBeveledBox(Point3{0.0f, 0.68f, 2.30f}, Point3{0.085f, 0.022f, 0.36f}, 0.008f, UV_EMITTER);
		mb.addTubeBetween(Point3{0.0f, -0.44f, 1.56f}, Point3{0.0f, -0.44f, 3.85f}, 0.16f, 0.16f, 18, UV_FRAME);
		mb.addHollowRing(Point3{0.0f, -0.44f, 3.45f}, Point3{0.0f, -0.44f, 3.62f}, 0.15f, 0.21f, 18, UV_ACCENT, UV_FRAME, UV_CHROME, 0.015f);
		mb.addBoxBetween(Point3{0.0f, -0.44f, 3.54f}, Point3{0.0f, 0.04f, 3.54f}, 0.36f, 0.22f, 0.025f, UV_FRAME);
		// Open 4-wall hollow choke with non-coplanar side walls tucked 0.01f inside front/back planes
		mb.addBeveledBox(Point3{0.0f, 0.52f, 4.18f}, Point3{0.62f, 0.09f, 0.28f}, 0.03f, UV_FRAME, Basis3{}, UV_CHROME);
		mb.addBeveledBox(Point3{0.0f, -0.44f, 4.18f}, Point3{0.62f, 0.09f, 0.28f}, 0.03f, UV_FRAME, Basis3{}, UV_CHROME);
		mb.addBeveledBox(Point3{-0.54f, 0.04f, 4.18f}, Point3{0.09f, 0.42f, 0.27f}, 0.03f, UV_FRAME, Basis3{}, UV_CHROME);
		mb.addBeveledBox(Point3{0.54f, 0.04f, 4.18f}, Point3{0.09f, 0.42f, 0.27f}, 0.03f, UV_FRAME, Basis3{}, UV_CHROME);
		mb.addHollowRing(Point3{0.0f, 0.04f, 3.92f}, Point3{0.0f, 0.04f, 4.48f}, 0.36f, 0.50f, 26, UV_CHROME, UV_BORE, UV_CHROME, 0.03f);
		mb.addHollowRing(Point3{0.0f, 0.04f, 4.24f}, Point3{0.0f, 0.04f, 4.34f}, 0.495f, 0.525f, 26, UV_EMITTER, UV_FRAME, UV_EMITTER, 0.008f);
		mb.addDeepBore(Point3{0.0f, 0.04f, 4.46f}, Point3{0.0f, 0.0f, 1.0f}, 0.39f, 0.34f, 0.72f, 24, UV_CHROME, UV_BORE);
		finishReport(report, 4.48f);
	}

	void buildBigBall(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.48f, 1.18f, 0.70f, 1.80f);
		const std::array<std::array<float, 3>, 3> rings = {{
			{2.18f, 0.80f, 1.00f},
			{3.32f, 0.86f, 1.08f},
			{4.46f, 0.92f, 1.16f}
		}};
		for (const auto& ring : rings) {
			mb.addHollowRing(Point3{0.0f, 0.0f, ring[0] - 0.18f}, Point3{0.0f, 0.0f, ring[0] + 0.18f}, ring[1], ring[2], 32, UV_PANEL_DARK, UV_EMITTER, UV_CHROME, 0.045f);
			mb.addHollowRing(Point3{0.0f, 0.0f, ring[0] - 0.08f}, Point3{0.0f, 0.0f, ring[0] + 0.08f}, ring[2] - 0.01f, ring[2] + 0.055f, 32, UV_ACCENT, UV_FRAME, UV_ACCENT, 0.015f);
		}
		for (int k = 0; k < 4; ++k) {
			const float ang = (static_cast<float>(k) * 90.0f + 45.0f) * (std::numbers::pi_v<float> / 180.0f);
			const Point3 radial{std::cos(ang), std::sin(ang), 0.0f};
			mb.addBoxBetween(Point3{0.0f, 0.0f, recEnd - 0.12f} + radial * 0.74f, Point3{0.0f, 0.0f, 5.18f} + radial * 1.10f, 0.19f, 0.19f, 0.035f, UV_FRAME, radial, UV_CHROME);
			mb.addBoxBetween(Point3{0.0f, 0.0f, 2.02f} + radial * 0.96f, Point3{0.0f, 0.0f, 4.92f} + radial * 1.04f, 0.055f, 0.04f, 0.008f, UV_EMITTER, radial);
		}
		mb.addHollowRing(Point3{0.0f, 0.0f, 4.90f}, Point3{0.0f, 0.0f, 5.34f}, 0.80f, 1.18f, 32, UV_FRAME, UV_CHROME, UV_CHROME, 0.05f);
		mb.addDeepBore(Point3{0.0f, 0.0f, 5.36f}, Point3{0.0f, 0.0f, 1.0f}, 1.12f, 0.78f, 0.44f, 28, UV_CHROME, UV_BORE);
		finishReport(report, 5.36f);
	}

	void buildLazerBasic(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.22f, 0.92f, 0.70f, 1.64f);
		for (const float sy : {-1.0f, 1.0f}) {
			mb.addBeveledBox(Point3{0.0f, sy * 0.34f, 2.86f}, Point3{0.56f, 0.095f, 1.24f}, 0.03f, UV_PANEL_DARK, Basis3{}, UV_CHROME);
		}
		for (const float sx : {-1.0f, 1.0f}) {
			for (const float sz : {2.05f, 3.05f}) {
				mb.addBoxBetween(Point3{sx * 0.50f, -0.34f, sz}, Point3{sx * 0.50f, 0.34f, sz}, 0.12f, 0.16f, 0.022f, UV_FRAME);
			}
			mb.addBeveledBox(Point3{sx * 0.56f, 0.0f, 2.55f}, Point3{0.04f, 0.24f, 0.65f}, 0.01f, UV_LOUVER);
		}
		mb.addBeveledBox(Point3{0.0f, 0.46f, 2.86f}, Point3{0.13f, 0.035f, 1.14f}, 0.01f, UV_EMITTER);
		mb.addBeveledBox(Point3{0.0f, -0.46f, 2.86f}, Point3{0.24f, 0.045f, 1.08f}, 0.015f, UV_COPPER_RAW);
		mb.addLathe({{0.0f, 0.26f}, {0.60f, 0.20f}, {2.20f, 0.18f}, {2.48f, 0.23f}}, 24, UV_CHROME, Point3{0.0f, 0.0f, recEnd - 0.04f});
		mb.addEmitterOptic(Point3{0.0f, 0.0f, 4.10f}, Point3{0.0f, 0.0f, 1.0f}, 0.22f, 0.09f, 20, UV_FRAME, UV_OPTIC, UV_EMITTER);
		finishReport(report, 4.18f);
	}

	void buildLazerMachineGun(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.30f, 0.90f, 0.70f, 1.74f);
		for (const float sx : {-1.0f, 1.0f}) {
			mb.addBeveledBox(Point3{sx * 0.78f, 0.0f, 1.80f}, Point3{0.16f, 0.34f, 0.72f}, 0.035f, UV_FRAME, Basis3{}, UV_CHROME);
			mb.addBeveledBox(Point3{sx * 0.94f, 0.0f, 1.80f}, Point3{0.035f, 0.24f, 0.62f}, 0.01f, UV_LOUVER);
			mb.addTubeBetween(Point3{sx * 0.78f, 0.24f, 1.15f}, Point3{sx * 0.78f, 0.24f, 2.45f}, 0.055f, 0.055f, 12, UV_COPPER_RAW);
		}
		for (const float ox : {-0.46f, 0.0f, 0.46f}) {
			mb.addLathe({{0.0f, 0.17f}, {0.45f, 0.14f}, {3.12f, 0.135f}}, 20, UV_BARREL, Point3{ox, 0.0f, recEnd - 0.04f});
			mb.addHollowRing(Point3{ox, 0.0f, 4.82f}, Point3{ox, 0.0f, 5.18f}, 0.10f, 0.185f, 20, UV_FRAME, UV_EMITTER, UV_CHROME, 0.02f);
			mb.addEmitterOptic(Point3{ox, 0.0f, 5.21f}, Point3{0.0f, 0.0f, 1.0f}, 0.145f, 0.07f, 16, UV_FRAME, UV_OPTIC, UV_EMITTER);
		}
		for (const float bz : {2.90f, 4.28f}) {
			mb.addBeveledBox(Point3{0.0f, 0.0f, bz}, Point3{0.68f, 0.20f, 0.15f}, 0.03f, UV_ALLOY, Basis3{}, UV_CHROME);
			mb.addBeveledBox(Point3{0.0f, 0.21f, bz}, Point3{0.54f, 0.03f, 0.075f}, 0.008f, UV_EMITTER);
		}
		finishReport(report, 5.25f);
	}

	void buildLazerDeletor(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.28f, 0.96f, 0.70f, 1.74f);
		for (const float sx : {-1.0f, 1.0f}) {
			mb.addSweptFin(Point3{sx * 0.60f, 0.08f, 1.24f}, Point3{0.0f, 0.0f, 1.0f}, Point3{sx, 0.0f, 0.0f}, 0.86f, 0.46f, 0.46f, 0.12f, 0.05f, -0.16f, UV_PANEL_DARK);
			mb.addBeveledBox(Point3{sx * 0.88f, 0.14f, 1.18f}, Point3{0.14f, 0.025f, 0.22f}, 0.006f, UV_EMITTER);
			mb.addBeveledBox(Point3{sx * 0.68f, 0.04f, 3.88f}, Point3{0.19f, 0.34f, 2.22f}, 0.045f, UV_ALLOY, Basis3{}, UV_CHROME);
			mb.addBeveledBox(Point3{sx * 0.48f, 0.04f, 3.92f}, Point3{0.035f, 0.12f, 1.95f}, 0.008f, UV_EMITTER);
			mb.addBeveledBox(Point3{sx * 0.87f, 0.04f, 3.55f}, Point3{0.035f, 0.22f, 1.48f}, 0.008f, UV_LOUVER);
			mb.addBeveledBox(Point3{sx * 0.68f, 0.04f, 6.26f}, Point3{0.21f, 0.36f, 0.22f}, 0.04f, UV_FRAME, Basis3{}, UV_CHROME);
			mb.addBeveledBox(Point3{sx * 0.48f, 0.04f, 6.28f}, Point3{0.03f, 0.20f, 0.14f}, 0.006f, UV_ACCENT);
		}
		mb.addBeveledBox(Point3{0.0f, 0.04f, 2.06f}, Point3{0.61f, 0.30f, 0.28f}, 0.04f, UV_FRAME, Basis3{}, UV_CHROME);
		mb.addLathe({{0.0f, 0.34f}, {0.55f, 0.28f}, {2.25f, 0.26f}}, 24, UV_BARREL, Point3{0.0f, 0.04f, recEnd - 0.04f});
		for (const float rz : {2.68f, 3.22f, 3.74f}) {
			mb.addHollowRing(Point3{0.0f, 0.04f, rz}, Point3{0.0f, 0.04f, rz + 0.10f}, 0.27f, 0.35f, 24, UV_COPPER_RAW, UV_EMITTER, UV_CHROME, 0.015f);
		}
		mb.addEmitterOptic(Point3{0.0f, 0.04f, 4.02f}, Point3{0.0f, 0.0f, 1.0f}, 0.28f, 0.12f, 22, UV_FRAME, UV_OPTIC, UV_EMITTER);
		finishReport(report, 6.48f);
	}

	// Approved hero redesign: LS-2 Shatter Array (7-lens mirror-chrome emitter orb + 4 open blast petals)
	void buildLazerShotgun(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.28f, 0.92f, 0.70f, 1.74f);

		mb.addBeveledBox(Point3{0.0f, 0.56f, 1.24f}, Point3{0.28f, 0.08f, 0.48f}, 0.02f, UV_FRAME);
		for (const float cz : {0.94f, 1.14f, 1.34f, 1.54f}) {
			mb.addHollowRing(Point3{0.0f, 0.72f, cz - 0.045f}, Point3{0.0f, 0.72f, cz + 0.045f}, 0.10f, 0.22f, 18, UV_COPPER_RAW, UV_EMITTER, UV_CHROME, 0.02f);
			mb.addTubeBetween(Point3{0.0f, 0.62f, cz}, Point3{0.0f, 0.72f, cz}, 0.08f, 0.08f, 12, UV_FRAME);
		}
		mb.addTubeBetween(Point3{0.0f, 0.72f, 0.86f}, Point3{0.0f, 0.72f, 1.62f}, 0.072f, 0.072f, 14, UV_EMITTER);

		mb.addLathe({{0.0f, 0.58f}, {0.14f, 0.84f}, {0.48f, 0.90f}, {0.68f, 0.86f}, {0.72f, 0.78f}}, 32, UV_FRAME, Point3{0.0f, 0.0f, recEnd - 0.08f}, Point3{0.0f, 0.0f, 1.0f}, true);
		mb.addHollowRing(Point3{0.0f, 0.0f, recEnd + 0.14f}, Point3{0.0f, 0.0f, recEnd + 0.34f}, 0.82f, 0.94f, 32, UV_ACCENT, UV_FRAME, UV_ACCENT, 0.03f);

		const Point3 ballC{0.0f, 0.0f, 2.78f};
		constexpr float BALL_R = 0.76f;
		mb.addSmoothSphere(ballC, BALL_R, 28, 40, UV_SPHERE_CHROME);
		mb.addTorus(ballC - Point3{0.0f, 0.0f, 0.08f}, Point3{0.0f, 0.0f, 1.0f}, BALL_R + 0.01f, 0.055f, 36, 10, UV_FRAME);
		mb.addTorus(ballC - Point3{0.0f, 0.0f, 0.08f}, Point3{0.0f, 0.0f, 1.0f}, BALL_R + 0.04f, 0.018f, 36, 8, UV_EMITTER);

		mb.addEmitterOptic(ballC + Point3{0.0f, 0.0f, BALL_R - 0.05f}, Point3{0.0f, 0.0f, 1.0f}, 0.255f, 0.115f, 22, UV_FRAME, UV_OPTIC, UV_EMITTER);
		constexpr float TILT = 38.0f * (std::numbers::pi_v<float> / 180.0f);
		for (int k = 0; k < 6; ++k) {
			const float az = static_cast<float>(k) * (std::numbers::pi_v<float> / 3.0f);
			const Point3 nDir{std::sin(TILT) * std::cos(az), std::sin(TILT) * std::sin(az), std::cos(TILT)};
			const Point3 portPos = ballC + nDir * (BALL_R - 0.015f);
			mb.addEmitterOptic(portPos, nDir, 0.195f, 0.095f, 18, UV_FRAME, UV_OPTIC, UV_EMITTER);
			const Point3 eqPt = ballC + Point3{std::cos(az), std::sin(az), 0.0f} * (BALL_R + 0.01f) - Point3{0.0f, 0.0f, 0.06f};
			mb.addTubeBetween(eqPt, portPos - nDir * 0.02f, 0.04f, 0.032f, 10, UV_COPPER_RAW);
		}

		for (int k = 0; k < 4; ++k) {
			const float ang = (static_cast<float>(k) * 90.0f + 45.0f) * (std::numbers::pi_v<float> / 180.0f);
			const Point3 radial{std::cos(ang), std::sin(ang), 0.0f};
			const Point3 p0 = Point3{0.0f, 0.0f, recEnd + 0.44f} + radial * 0.84f;
			const Point3 p1 = Point3{0.0f, 0.0f, 3.84f} + radial * 1.18f;
			mb.addBeveledBox(p0, Point3{0.26f, 0.12f, 0.16f}, 0.03f, UV_FRAME, Basis3{}, UV_CHROME);
			mb.addBoxBetween(p0, p1, 0.44f, 0.13f, 0.032f, UV_PANEL_DARK, radial, UV_CHROME);
			mb.addBoxBetween(p0 + radial * 0.075f, p1 - Point3{0.0f, 0.0f, 0.14f} + radial * 0.075f, 0.12f, 0.045f, 0.012f, UV_ALLOY, radial);
			const Point3 in0 = p0 + Point3{0.0f, 0.0f, 0.24f} - radial * 0.068f;
			const Point3 in1 = p1 - Point3{0.0f, 0.0f, 0.10f} - radial * 0.068f;
			mb.addBoxBetween(in0, in1, 0.20f, 0.028f, 0.008f, UV_COPPER_RAW, radial);
			mb.addBoxBetween(in0 + Point3{0.0f, 0.0f, 0.20f} - radial * 0.016f, in1 - radial * 0.016f, 0.048f, 0.016f, 0.004f, UV_EMITTER, radial);
		}
		finishReport(report, 4.00f);
	}

	void buildMissileBasic(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		mb.addBeveledBox(Point3{0.0f, 0.04f, 1.98f}, Point3{0.76f, 0.48f, 1.24f}, 0.095f, UV_ALLOY, Basis3{}, UV_CHROME);
		for (const float bz : {1.18f, 2.86f}) {
			mb.addBeveledBox(Point3{0.0f, 0.04f, bz}, Point3{0.84f, 0.52f, 0.12f}, 0.03f, UV_PANEL_DARK, Basis3{}, UV_CHROME);
		}
		for (const float sx : {-1.0f, 1.0f}) {
			mb.addHollowRing(Point3{sx * 0.38f, 0.04f, 3.12f}, Point3{sx * 0.38f, 0.04f, 3.50f}, 0.20f, 0.30f, 22, UV_FRAME, UV_BORE, UV_CHROME, 0.03f);
			mb.addHollowRing(Point3{sx * 0.38f, 0.04f, 3.30f}, Point3{sx * 0.38f, 0.04f, 3.40f}, 0.295f, 0.325f, 22, UV_EMITTER, UV_FRAME, UV_EMITTER, 0.008f);
			mb.addTubeBetween(Point3{sx * 0.38f, 0.04f, 3.10f}, Point3{sx * 0.38f, 0.04f, 3.15f}, 0.18f, 0.18f, 18, UV_BORE, false, true);
			mb.addBeveledBox(Point3{sx * 0.77f, 0.04f, 1.88f}, Point3{0.03f, 0.11f, 0.48f}, 0.01f, UV_ACCENT);
			mb.addBeveledBox(Point3{sx * 0.79f, 0.04f, 2.56f}, Point3{0.02f, 0.055f, 0.14f}, 0.006f, UV_EMITTER);
		}
		mb.addTubeBetween(Point3{0.0f, 0.48f, 1.72f}, Point3{0.0f, 0.72f, 1.72f}, 0.12f, 0.10f, 16, UV_FRAME, false, false);
		mb.addTubeBetween(Point3{0.0f, 0.66f, 1.72f}, Point3{0.0f, 0.90f, 1.72f}, 0.22f, 0.20f, 20, UV_PANEL_DARK);
		mb.addEmitterOptic(Point3{0.0f, 0.79f, 1.94f}, Point3{0.0f, 0.0f, 1.0f}, 0.115f, 0.08f, 14, UV_CHROME, UV_OPTIC, UV_EMITTER);
		finishReport(report, 3.50f);
	}

	void buildSwarm(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		mb.addBeveledBox(Point3{0.0f, 0.0f, 1.84f}, Point3{0.70f, 0.70f, 1.12f}, 0.10f, UV_ALLOY, Basis3{}, UV_CHROME);
		for (const float bz : {1.12f, 2.66f}) {
			mb.addBeveledBox(Point3{0.0f, 0.0f, bz}, Point3{0.74f, 0.74f, 0.12f}, 0.035f, UV_PANEL_DARK, Basis3{}, UV_CHROME);
		}
		for (const float ox : {-0.34f, 0.34f}) {
			for (const float oy : {-0.34f, 0.34f}) {
				mb.addHollowRing(Point3{ox, oy, 2.88f}, Point3{ox, oy, 3.24f}, 0.16f, 0.24f, 20, UV_FRAME, UV_BORE, UV_CHROME, 0.024f);
				mb.addHollowRing(Point3{ox, oy, 3.06f}, Point3{ox, oy, 3.16f}, 0.235f, 0.26f, 20, UV_ACCENT, UV_FRAME, UV_ACCENT, 0.008f);
				mb.addTubeBetween(Point3{ox, oy, 2.92f}, Point3{ox, oy, 2.98f}, 0.145f, 0.145f, 16, UV_BORE, false, true);
			}
		}
		for (const float sy : {-1.0f, 1.0f}) {
			mb.addBeveledBox(Point3{0.0f, sy * 0.72f, 1.84f}, Point3{0.46f, 0.04f, 0.88f}, 0.015f, UV_FRAME);
			mb.addBeveledBox(Point3{0.0f, sy * 0.76f, 1.84f}, Point3{0.12f, 0.02f, 0.72f}, 0.006f, UV_EMITTER);
		}
		for (const float sx : {-1.0f, 1.0f}) {
			mb.addBeveledBox(Point3{sx * 0.72f, 0.0f, 1.84f}, Point3{0.035f, 0.44f, 0.82f}, 0.01f, UV_LOUVER);
		}
		finishReport(report, 3.24f);
	}

	void buildTorpedo(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		for (const float sx : {-1.0f, 1.0f}) {
			mb.addBoxBetween(Point3{sx * 0.34f, 0.08f, -1.78f}, Point3{sx * 0.34f, 0.08f, -2.38f}, 0.10f, 0.14f, 0.015f, UV_FRAME);
		}
		mb.addBeveledBox(Point3{0.0f, 0.08f, -2.42f}, Point3{0.60f, 0.32f, 0.07f}, 0.025f, UV_PANEL_DARK, Basis3{}, UV_CHROME);
		mb.addBeveledBox(Point3{0.0f, 0.04f, 2.24f}, Point3{0.80f, 0.64f, 1.50f}, 0.095f, UV_ALLOY, Basis3{}, UV_CHROME);
		for (const float bz : {1.28f, 3.30f}) {
			mb.addBeveledBox(Point3{0.0f, 0.04f, bz}, Point3{0.89f, 0.68f, 0.14f}, 0.035f, UV_PANEL_DARK, Basis3{}, UV_CHROME);
		}
		mb.addBeveledBox(Point3{0.0f, 0.70f, 2.24f}, Point3{0.56f, 0.05f, 1.18f}, 0.02f, UV_FRAME);
		mb.addBeveledBox(Point3{0.0f, 0.75f, 2.24f}, Point3{0.14f, 0.02f, 1.04f}, 0.006f, UV_EMITTER);
		for (const float sx : {-1.0f, 1.0f}) {
			mb.addBeveledBox(Point3{sx * 0.82f, 0.04f, 2.24f}, Point3{0.04f, 0.40f, 1.24f}, 0.015f, UV_LOUVER);
			mb.addBeveledBox(Point3{sx * 0.84f, 0.48f, 2.24f}, Point3{0.025f, 0.03f, 1.00f}, 0.008f, UV_ACCENT);
		}
		for (int row = 0; row < 3; ++row) {
			const float py = 0.04f + (static_cast<float>(row) - 1.0f) * 0.32f;
			for (int col = 0; col < 4; ++col) {
				const float px = (static_cast<float>(col) - 1.5f) * 0.35f;
				mb.addHollowRing(Point3{px, py, 3.68f}, Point3{px, py, 4.00f}, 0.085f, 0.13f, 16, UV_FRAME, UV_BORE, UV_CHROME, 0.016f);
				mb.addTubeBetween(Point3{px, py, 3.72f}, Point3{px, py, 3.78f}, 0.072f, 0.072f, 14, UV_BORE, false, true);
			}
		}
		finishReport(report, 4.00f);
	}

	void buildNuke(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		const float recEnd = addReceiverCollar(mb, 1.42f, 1.10f, 0.70f, 1.68f);
		for (const float sx : {-1.0f, 1.0f}) {
			mb.addTubeBetween(Point3{sx * 0.78f, -0.06f, 1.22f}, Point3{sx * 0.72f, -0.06f, 2.66f}, 0.115f, 0.105f, 16, UV_CHROME);
		}
		mb.addLathe({{0.0f, 0.74f}, {1.15f, 0.70f}, {1.28f, 0.62f}, {2.92f, 0.56f}, {3.08f, 0.68f}, {3.72f, 0.68f}}, 32, UV_BARREL, Point3{0.0f, 0.04f, recEnd - 0.10f});
		const std::array<Point2, 4> bands = {{{2.05f, 0.80f}, {2.60f, 0.78f}, {3.55f, 0.69f}, {4.20f, 0.66f}}};
		for (const Point2 band : bands) {
			mb.addHollowRing(Point3{0.0f, 0.04f, band.x}, Point3{0.0f, 0.04f, band.x + 0.18f}, band.y - 0.11f, band.y, 32, UV_COPPER_RAW, UV_FRAME, UV_CHROME, 0.025f);
		}
		mb.addBeveledBox(Point3{0.0f, 0.78f, 2.28f}, Point3{0.14f, 0.04f, 0.52f}, 0.01f, UV_EMITTER);
		mb.addHollowRing(Point3{0.0f, 0.04f, 4.92f}, Point3{0.0f, 0.04f, 5.10f}, 0.62f, 0.73f, 32, UV_EMITTER, UV_FRAME, UV_CHROME, 0.018f);
		mb.addDeepBore(Point3{0.0f, 0.04f, 5.30f}, Point3{0.0f, 0.0f, 1.0f}, 0.68f, 0.44f, 0.85f, 28, UV_CHROME, UV_BORE);
		finishReport(report, 5.30f);
	}

	void buildMissileSniper(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		mb.addBeveledBox(Point3{0.0f, 0.04f, 2.66f}, Point3{0.50f, 0.48f, 1.94f}, 0.08f, UV_ALLOY, Basis3{}, UV_CHROME);
		for (const float bz : {1.58f, 3.82f}) {
			mb.addBeveledBox(Point3{0.0f, 0.04f, bz}, Point3{0.58f, 0.52f, 0.14f}, 0.03f, UV_PANEL_DARK, Basis3{}, UV_CHROME);
		}
		for (const float sx : {-1.0f, 1.0f}) {
			mb.addBeveledBox(Point3{sx * 0.51f, 0.04f, 2.25f}, Point3{0.03f, 0.16f, 1.15f}, 0.01f, UV_LOUVER);
			mb.addBeveledBox(Point3{sx * 0.51f, 0.28f, 3.45f}, Point3{0.025f, 0.035f, 0.50f}, 0.008f, UV_EMITTER);
		}
		mb.addBoxBetween(Point3{0.0f, 0.48f, 2.26f}, Point3{0.0f, 0.78f, 2.38f}, 0.14f, 0.16f, 0.02f, UV_FRAME);
		mb.addLathe({{0.0f, 0.08f}, {0.04f, 0.22f}, {0.12f, 0.34f}, {0.16f, 0.36f}}, 24, UV_CHROME, Point3{0.0f, 0.90f, 2.32f}, Point3{0.0f, 0.0f, 1.0f}, true);
		mb.addEmitterOptic(Point3{0.0f, 0.90f, 2.46f}, Point3{0.0f, 0.0f, 1.0f}, 0.10f, 0.08f, 16, UV_ACCENT, UV_OPTIC, UV_EMITTER);
		mb.addHollowRing(Point3{0.0f, 0.04f, 4.52f}, Point3{0.0f, 0.04f, 4.98f}, 0.28f, 0.42f, 24, UV_FRAME, UV_BORE, UV_CHROME, 0.035f);
		mb.addHollowRing(Point3{0.0f, 0.04f, 4.74f}, Point3{0.0f, 0.04f, 4.86f}, 0.41f, 0.455f, 24, UV_EMITTER, UV_FRAME, UV_CHROME, 0.01f);
		mb.addTubeBetween(Point3{0.0f, 0.04f, 4.58f}, Point3{0.0f, 0.04f, 4.64f}, 0.26f, 0.26f, 20, UV_BORE, false, true);
		finishReport(report, 4.98f);
	}

	void buildFlares(MeshBuilder& mb, const Settings& settings, GenerationReport& report) {
		buildPivotBallWithDetails(mb, settings.baseRadius);
		mb.addBeveledBox(Point3{0.0f, 0.04f, 1.24f}, Point3{0.64f, 0.44f, 0.56f}, 0.07f, UV_ALLOY, Basis3{}, UV_CHROME);
		mb.addBeveledBox(Point3{0.0f, 0.50f, 1.24f}, Point3{0.42f, 0.04f, 0.38f}, 0.015f, UV_PANEL_DARK);
		mb.addBeveledBox(Point3{0.0f, 0.54f, 1.24f}, Point3{0.28f, 0.02f, 0.24f}, 0.006f, UV_EMITTER);
		for (const float sx : {-1.0f, 1.0f}) {
			const Point3 aim = safeNormalize(Point3{sx * 0.707f, 0.0f, 0.707f}, Point3{0.0f, 0.0f, 1.0f});
			const Point3 cheekRoot{sx * 0.34f, 0.04f, 1.66f};
			mb.addBoxBetween(cheekRoot, cheekRoot + aim * 0.46f, 0.52f, 0.62f, 0.04f, UV_FRAME, Point3{0.0f, 1.0f, 0.0f}, UV_CHROME);
			const Point3 sideVec = safeNormalize(Point3{-aim.z, 0.0f, aim.x}, Point3{1.0f, 0.0f, 0.0f});
			for (const float ry : {-0.18f, 0.18f}) {
				for (const float offSide : {-0.14f, 0.14f}) {
					const Point3 tBase = cheekRoot + sideVec * offSide + Point3{0.0f, ry, 0.0f};
					const Point3 tTop = tBase + aim * 0.96f;
					mb.addTubeBetween(tBase, tTop, 0.105f, 0.10f, 16, UV_BARREL, false, false);
					mb.addHollowRing(tTop - aim * 0.16f, tTop - aim * 0.08f, 0.098f, 0.118f, 16, UV_COPPER_RAW, UV_FRAME, UV_CHROME, 0.008f);
					mb.addDeepBore(tTop + aim * 0.02f, aim, 0.10f, 0.068f, 0.28f, 14, UV_CHROME, UV_BORE);
				}
			}
		}
		finishReport(report, 2.60f);
	}

	// Deterministic PBR 4x4 atlas builder
	struct PbrAtlas {
		TextureData albedo;
		TextureData normal;
		TextureData metalness;
		TextureData roughness;
		TextureData ao;
	};

	struct TileSample {
		RgbF rgb;
		float metal = 0.0f;
		float rough = 0.5f;
		float ao = 1.0f;
		float height = 0.5f;
		float gritSlope = 0.0f;
	};

	float hashNoise01(std::uint32_t x, std::uint32_t y, std::uint32_t seed) {
		std::uint32_t h = x * 374761393u + y * 668265263u + seed * 1442695041u;
		h = (h ^ (h >> 13u)) * 1274126177u;
		h = h ^ (h >> 16u);
		return static_cast<float>(h) / 4294967295.0f;
	}

	std::vector<float> buildBrushedNoise(int ts, std::uint32_t seed, int stretch) {
		std::vector<float> raw(static_cast<std::size_t>(ts * ts), 0.0f);
		for (int y = 0; y < ts; ++y) {
			for (int x = 0; x < ts; ++x) {
				raw[static_cast<std::size_t>(y * ts + x)] = hashNoise01(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), seed);
			}
		}
		const int half = std::max(1, stretch / 2);
		std::vector<float> out(raw.size(), 0.0f);
		float minV = 1.0f;
		float maxV = 0.0f;
		for (int y = 0; y < ts; ++y) {
			for (int x = 0; x < ts; ++x) {
				float sum = 0.0f;
				int count = 0;
				for (int dx = -half; dx <= half; ++dx) {
					const int sx = (x + dx + ts) % ts;
					sum += raw[static_cast<std::size_t>(y * ts + sx)];
					++count;
				}
				const float val = sum / static_cast<float>(count);
				out[static_cast<std::size_t>(y * ts + x)] = val;
				minV = std::min(minV, val);
				maxV = std::max(maxV, val);
			}
		}
		const float invSpan = 1.0f / std::max(1e-5f, maxV - minV);
		for (float& v : out) {
			v = (v - minV) * invSpan;
		}
		return out;
	}

	RgbF scaleRgb(RgbF c, float s) {
		return RgbF{c.r * s, c.g * s, c.b * s};
	}

	RgbF familyGlowColor(Archetype archetype) {
		if (archetype == Archetype::LazerBasic || archetype == Archetype::LazerMachineGun
			|| archetype == Archetype::LazerDeletor || archetype == Archetype::LazerShotgun) {
			return LASER_GLOW;
		}
		if (archetype == Archetype::MissileBasic || archetype == Archetype::Swarm
			|| archetype == Archetype::Torpedo || archetype == Archetype::Nuke
			|| archetype == Archetype::MissileSniper || archetype == Archetype::Flares) {
			return MISSILE_GLOW;
		}
		return KINETIC_GLOW;
	}

	std::uint8_t toByte(float val, float low = 0.0f, float high = 255.0f) {
		return static_cast<std::uint8_t>(std::clamp(val, low, high));
	}

	void writeRgbaPixel(TextureData& tex, int idx, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
		tex.rgba[idx] = r;
		tex.rgba[idx + 1] = g;
		tex.rgba[idx + 2] = b;
		tex.rgba[idx + 3] = 255;
	}

	TileSample evaluateTileSample(
		int tileIndex,
		float u,
		float v,
		float brushH,
		float brushF,
		float brushS,
		float brushHT,
		float gritVal,
		RgbF glow
	) {
		const float edge = std::min({u, 1.0f - u, v, 1.0f - v});
		const float pi = std::numbers::pi_v<float>;
		TileSample s{ALLOY_RGB, ALLOY_METAL, ALLOY_ROUGH, 1.0f, 0.5f, 0.0f};

		if (tileIndex == 0) { // UV_ALLOY
			const float ao = 1.0f - (1.0f - gritVal) * GRIT_AO_ARMOR;
			s = {scaleRgb(ALLOY_RGB, 0.90f + 0.14f * brushH + (gritVal - 0.5f) * 0.04f), ALLOY_METAL, ALLOY_ROUGH + gritVal * GRIT_ROUGH_ARMOR, ao, 0.54f + (brushH - 0.5f) * 0.04f, GRIT_SLOPE_ARMOR};
			if (edge > 0.095f && edge < 0.112f) {
				s.rgb = scaleRgb(s.rgb, 0.62f);
				s.height = 0.24f;
				s.ao = 0.58f;
				s.rough += 0.16f;
			}
			for (const float bx : {0.16f, 0.84f}) {
				for (const float by : {0.16f, 0.84f}) {
					const float dist = std::hypot(u - bx, v - by);
					if (dist < 0.019f) {
						s.height = 0.78f;
						s.rgb = scaleRgb(s.rgb, 1.28f);
					} else if (dist < 0.028f) {
						s.height = 0.30f;
						s.ao = 0.65f;
					}
				}
			}
			return s;
		}
		if (tileIndex == 1) { // UV_FRAME
			const float ao = 1.0f - (1.0f - gritVal) * GRIT_AO_ARMOR;
			s = {scaleRgb(FRAME_RGB, 0.88f + 0.16f * brushF + (gritVal - 0.5f) * 0.04f), FRAME_METAL, FRAME_ROUGH + gritVal * GRIT_ROUGH_ARMOR, ao, 0.52f + (brushF - 0.5f) * 0.06f, GRIT_SLOPE_ARMOR};
			if (edge > 0.09f && edge < 0.105f) {
				s.rgb = scaleRgb(s.rgb, 0.65f);
				s.height = 0.30f;
				s.ao = 0.58f;
			}
			return s;
		}
		if (tileIndex == 2) { // UV_CHROME
			s = {scaleRgb(CHROME_RGB, 0.94f + 0.09f * brushH), CHROME_METAL, CHROME_ROUGH + gritVal * GRIT_ROUGH_CHROME, 1.0f, 0.50f + (brushH - 0.5f) * 0.015f, GRIT_SLOPE_CHROME};
			if (std::sin(v * pi * 16.0f) > 0.965f) {
				s.rgb = scaleRgb(s.rgb, 0.80f);
				s.height = 0.36f;
				s.ao = 0.78f;
			}
			return s;
		}
		if (tileIndex == 3) { // UV_ACCENT
			const float coil = 0.5f + 0.5f * std::sin(v * pi * 20.0f);
			return {scaleRgb(ACCENT_RGB, 0.78f + 0.30f * coil + 0.06f * brushH), ACCENT_METAL, ACCENT_ROUGH + (1.0f - coil) * 0.07f + gritVal * GRIT_ROUGH_MACHINED, 0.64f + 0.36f * coil, 0.40f + 0.28f * coil, GRIT_SLOPE_MACHINED};
		}
		if (tileIndex == 4) { // UV_BARREL
			const float flute = 0.5f + 0.5f * std::cos(u * pi * 16.0f);
			s = {scaleRgb(BARREL_RGB, 0.78f + 0.32f * flute + 0.06f * brushHT), BARREL_METAL, BARREL_ROUGH + (1.0f - flute) * 0.08f + gritVal * GRIT_ROUGH_MACHINED, 0.60f + 0.40f * flute, 0.32f + 0.32f * flute, GRIT_SLOPE_MACHINED};
			if (std::abs(std::fmod(v * 4.0f, 1.0f) - 0.5f) < 0.055f) {
				s.rgb = scaleRgb(s.rgb, 0.62f);
				s.height = 0.20f;
				s.ao = 0.48f;
			}
			return s;
		}
		if (tileIndex == 5) { // UV_LOUVER
			if (edge < 0.10f) {
				return {FRAME_RGB, FRAME_METAL, FRAME_ROUGH + gritVal * 0.08f, 0.92f, 0.66f, GRIT_SLOPE_ARMOR};
			}
			const bool finTop = std::fmod(u * 14.0f, 1.0f) < 0.38f;
			return finTop
				? TileSample{scaleRgb(BARREL_RGB, 1.15f), 0.94f, 0.34f + gritVal * 0.08f, 0.98f, 0.80f, GRIT_SLOPE_MACHINED}
				: TileSample{scaleRgb(FRAME_RGB, 0.38f), 0.55f, 0.70f, 0.28f, 0.14f, 0.0f};
		}
		if (tileIndex == 6) { // UV_BORE
			const float rifling = 0.5f + 0.5f * std::sin((u * 18.0f + v * 5.0f) * pi);
			return {scaleRgb(BORE_RGB, 0.68f + 0.45f * rifling), 0.08f, 0.90f, 0.24f + 0.16f * rifling, 0.40f + 0.16f * rifling, 0.0f};
		}
		if (tileIndex == 7) { // UV_EMITTER
			const float filament = std::clamp(1.0f - std::abs(v - 0.5f) * 1.8f, 0.0f, 1.0f);
			RgbF c = scaleRgb(glow, 0.94f * (0.62f + 0.58f * filament));
			if (edge < 0.085f) {
				return {scaleRgb(c, 0.22f), 0.88f, 0.30f, 0.72f, 0.48f, 0.0f};
			}
			return {c, 0.12f, 0.07f, 1.0f, 0.48f, 0.0f};
		}
		if (tileIndex == 8) { // UV_OPTIC
			const float rad = std::hypot(u - 0.5f, v - 0.5f) * 2.0f;
			const float ring = std::clamp(std::exp(-((rad - 0.48f) * (rad - 0.48f)) / 0.018f) + 0.65f * std::exp(-(rad * rad) / 0.06f), 0.0f, 1.0f);
			const RgbF base{glow.r * 0.16f + 6.0f + glow.r * 0.90f * ring, glow.g * 0.16f + 10.0f + glow.g * 0.90f * ring, glow.b * 0.16f + 14.0f + glow.b * 0.90f * ring};
			return {base, 0.45f, 0.06f, std::clamp(1.0f - rad * 0.38f, 0.55f, 1.0f), 0.50f + 0.09f * std::cos(rad * pi * 8.0f), 0.0f};
		}
		if (tileIndex == 9) { // UV_SPHERE_ALLOY (seamless)
			const float wave = 0.5f + 0.5f * std::sin(v * pi * 10.0f);
			const float ao = 0.99f - (1.0f - gritVal) * GRIT_AO_ARMOR;
			return {scaleRgb(ALLOY_RGB, 0.91f + 0.11f * brushS + 0.04f * wave + (gritVal - 0.5f) * 0.04f), ALLOY_METAL, ALLOY_ROUGH + gritVal * GRIT_ROUGH_ARMOR, ao, 0.50f + (brushS - 0.5f) * 0.03f + (wave - 0.5f) * 0.018f, GRIT_SLOPE_ARMOR};
		}
		if (tileIndex == 10) { // UV_SPHERE_CHROME (seamless)
			return {scaleRgb(CHROME_RGB, 0.95f + 0.08f * brushS), CHROME_METAL, CHROME_ROUGH + gritVal * GRIT_ROUGH_CHROME, 1.0f, 0.50f + (brushS - 0.5f) * 0.012f, GRIT_SLOPE_CHROME};
		}
		if (tileIndex == 11) { // UV_SHROUD_PERF
			const float pu = std::fmod(u * 12.0f, 1.0f) - 0.5f;
			const float pv = std::fmod(v * 8.0f, 1.0f) - 0.5f;
			const bool slot = (std::abs(pu) < 0.28f) && (std::abs(pv) < 0.19f);
			return slot
				? TileSample{BORE_RGB, 0.18f, 0.85f, 0.22f, 0.10f, 0.0f}
				: TileSample{scaleRgb(BARREL_RGB, 0.98f), BARREL_METAL, BARREL_ROUGH + 0.06f + gritVal * 0.08f, 0.96f, 0.72f, GRIT_SLOPE_MACHINED};
		}
		if (tileIndex == 12) { // UV_PANEL_DARK
			const float ao = 0.98f - (1.0f - gritVal) * GRIT_AO_ARMOR;
			s = {scaleRgb(FRAME_RGB, 1.15f * (0.90f + 0.14f * brushF + (gritVal - 0.5f) * 0.04f)), 0.90f, (FRAME_ROUGH - 0.04f) + gritVal * (GRIT_ROUGH_ARMOR - 0.01f), ao, 0.54f + (brushF - 0.5f) * 0.05f, GRIT_SLOPE_ARMOR * 0.93f};
			const bool seam = (edge > 0.09f && edge < 0.106f) || (std::abs(u - 0.5f) < 0.008f && edge > 0.09f);
			if (seam) {
				s.rgb = scaleRgb(s.rgb, 0.56f);
				s.height = 0.22f;
				s.ao = 0.52f;
			}
			return s;
		}
		if (tileIndex == 13) { // UV_COPPER_RAW
			const float coil = 0.5f + 0.5f * std::sin(v * pi * 22.0f);
			return {scaleRgb(COPPER_RGB, 0.76f + 0.34f * coil), COPPER_METAL, COPPER_ROUGH + (1.0f - coil) * 0.07f + gritVal * GRIT_ROUGH_MACHINED, 0.64f + 0.36f * coil, 0.38f + 0.28f * coil, GRIT_SLOPE_MACHINED};
		}
		return {FRAME_RGB, FRAME_METAL, FRAME_ROUGH, 1.0f, 0.5f, 0.0f};
	}

	PbrAtlas generatePbrTextureSet(int width, int height, Archetype archetype) {
		PbrAtlas atlas;
		const auto initTex = [&](TextureData& tex) {
			tex.width = width;
			tex.height = height;
			tex.rgba.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u, 255);
		};
		initTex(atlas.albedo);
		initTex(atlas.normal);
		initTex(atlas.metalness);
		initTex(atlas.roughness);
		initTex(atlas.ao);

		const int tsW = std::max(1, width / 4);
		const int tsH = std::max(1, height / 4);
		const int ts = std::min(tsW, tsH);
		const std::vector<float> brushH = buildBrushedNoise(ts, 11u, std::max(3, ts / 10));
		const std::vector<float> brushF = buildBrushedNoise(ts, 23u, std::max(3, ts / 18));
		const std::vector<float> brushS = buildBrushedNoise(ts, 37u, std::max(3, ts / 8));
		std::vector<float> heights(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0.5f);
		std::vector<float> gritSlopes(heights.size(), 0.0f);
		const RgbF glow = familyGlowColor(archetype);

		for (int y = 0; y < height; ++y) {
			const int row = std::min(3, y / tsH);
			const int ly = y - row * tsH;
			const float v = static_cast<float>(ly) / static_cast<float>(tsH);
			const int ny = ly % ts;
			for (int x = 0; x < width; ++x) {
				const int col = std::min(3, x / tsW);
				const int lx = x - col * tsW;
				const float u = static_cast<float>(lx) / static_cast<float>(tsW);
				const int nx = lx % ts;
				const std::size_t nIdx = static_cast<std::size_t>(ny * ts + nx);
				const std::size_t ntIdx = static_cast<std::size_t>(nx * ts + ny);

				const float gritVal = hashNoise01(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), GRIT_VALUE_SEED);
				const TileSample s = evaluateTileSample(row * 4 + col, u, v, brushH[nIdx], brushF[nIdx], brushS[nIdx], brushH[ntIdx], gritVal, glow);
				const int px = (y * width + x) * 4;
				writeRgbaPixel(atlas.albedo, px, toByte(s.rgb.r), toByte(s.rgb.g), toByte(s.rgb.b));
				const std::uint8_t mByte = toByte(s.metal * 255.0f);
				const std::uint8_t rByte = toByte(s.rough * 255.0f, 6.0f, 255.0f);
				const std::uint8_t aByte = toByte(s.ao * 255.0f);
				writeRgbaPixel(atlas.metalness, px, mByte, mByte, mByte);
				writeRgbaPixel(atlas.roughness, px, rByte, rByte, rByte);
				writeRgbaPixel(atlas.ao, px, aByte, aByte, aByte);
				const std::size_t cellIdx = static_cast<std::size_t>(y * width + x);
				heights[cellIdx] = s.height;
				gritSlopes[cellIdx] = s.gritSlope;
			}
		}

		// Sobel/central-difference tangent-space normal map + uncorrelated mineral grit (OpenGL +Y, nz > 128)
		constexpr float NORMAL_STRENGTH = 3.2f;
		for (int y = 0; y < height; ++y) {
			const int ym = (y - 1 + height) % height;
			const int yp = (y + 1) % height;
			for (int x = 0; x < width; ++x) {
				const int xm = (x - 1 + width) % width;
				const int xp = (x + 1) % width;
				const std::size_t cellIdx = static_cast<std::size_t>(y * width + x);
				const float gSlope = gritSlopes[cellIdx];
				const float gritX = (hashNoise01(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), GRIT_SLOPE_X_SEED) * 2.0f - 1.0f) * gSlope;
				const float gritY = (hashNoise01(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), GRIT_SLOPE_Y_SEED) * 2.0f - 1.0f) * gSlope;
				const float gx = (heights[static_cast<std::size_t>(y * width + xp)] - heights[static_cast<std::size_t>(y * width + xm)]) * NORMAL_STRENGTH + gritX;
				const float gy = (heights[static_cast<std::size_t>(yp * width + x)] - heights[static_cast<std::size_t>(ym * width + x)]) * NORMAL_STRENGTH + gritY;
				const float invLen = 1.0f / std::sqrt(gx * gx + gy * gy + 1.0f);
				const int px = (y * width + x) * 4;
				writeRgbaPixel(
					atlas.normal,
					px,
					toByte((-gx * invLen * 0.5f + 0.5f) * 255.0f),
					toByte((gy * invLen * 0.5f + 0.5f) * 255.0f),
					toByte((invLen * 0.5f + 0.5f) * 255.0f, 129.0f, 255.0f)
				);
			}
		}
		return atlas;
	}

	Settings makeDefaults(const char* id, Archetype archetype, std::uint32_t seed, float barrelLength, float barrelRadius) {
		Settings s;
		s.id = id;
		s.archetype = archetype;
		s.seed = seed;
		s.baseRadius = 1.0f;
		s.baseHeight = 0.10f;
		s.barrelLength = barrelLength;
		s.barrelRadius = barrelRadius;
		s.textureWidth = DEFAULT_TEX_SIZE;
		s.textureHeight = DEFAULT_TEX_SIZE;
		return s;
	}
}

namespace gen_model::turret {

Settings defaultBasicShooter() { return makeDefaults("basic_shooter", Archetype::BasicShooter, 1001u, 5.20f, 0.42f); }
Settings defaultHeavyMgRifle() { return makeDefaults("heavy_mg_rifle", Archetype::HeavyMgRifle, 2002u, 6.80f, 0.46f); }
Settings defaultLazerDeletor() { return makeDefaults("lazer_deletor", Archetype::LazerDeletor, 3003u, 7.00f, 0.45f); }
Settings defaultLazerShotgun() { return makeDefaults("lazer_shotgun", Archetype::LazerShotgun, 4004u, 4.50f, 0.48f); }
Settings defaultSniper() { return makeDefaults("sniper", Archetype::Sniper, 5005u, 6.80f, 0.42f); }
Settings defaultBurstSniper() { return makeDefaults("burstSniper", Archetype::BurstSniper, 6006u, 5.80f, 0.44f); }
Settings defaultMachineGun() { return makeDefaults("machineGun", Archetype::MachineGun, 7007u, 5.20f, 0.45f); }
Settings defaultShotgun() { return makeDefaults("shotgun", Archetype::Shotgun, 8008u, 4.00f, 0.50f); }
Settings defaultBigBall() { return makeDefaults("bigBall", Archetype::BigBall, 9009u, 5.00f, 0.60f); }
Settings defaultLazerBasic() { return makeDefaults("lazerBasic", Archetype::LazerBasic, 1010u, 4.00f, 0.44f); }
Settings defaultLazerMachineGun() { return makeDefaults("lazerMachineGun", Archetype::LazerMachineGun, 1111u, 4.80f, 0.46f); }
Settings defaultMissileBasic() { return makeDefaults("missileBasic", Archetype::MissileBasic, 1212u, 3.80f, 0.50f); }
Settings defaultSwarm() { return makeDefaults("swarm", Archetype::Swarm, 1313u, 3.60f, 0.48f); }
Settings defaultTorpedo() { return makeDefaults("torpedo", Archetype::Torpedo, 1414u, 4.80f, 0.55f); }
Settings defaultNuke() { return makeDefaults("nuke", Archetype::Nuke, 1515u, 4.70f, 0.58f); }
Settings defaultMissileSniper() { return makeDefaults("missileSniper", Archetype::MissileSniper, 1616u, 5.20f, 0.45f); }
Settings defaultFlares() { return makeDefaults("flares", Archetype::Flares, 1717u, 3.20f, 0.40f); }

GeneratedTurret generate(const Settings& settings) {
	if (settings.baseRadius <= 0.0f || settings.baseHeight <= 0.0f) {
		throw std::invalid_argument("Turret base dimensions must be positive");
	}
	if (settings.barrelLength <= 0.0f || settings.barrelRadius <= 0.0f) {
		throw std::invalid_argument("Turret barrel dimensions must be positive");
	}

	MeshBuilder builder;
	GenerationReport report;
	report.id = settings.id;
	report.archetype = settings.archetype;

	switch (settings.archetype) {
		case Archetype::BasicShooter: buildBasicShooter(builder, settings, report); break;
		case Archetype::HeavyMgRifle: buildHeavyMgRifle(builder, settings, report); break;
		case Archetype::Sniper: buildSniper(builder, settings, report); break;
		case Archetype::BurstSniper: buildBurstSniper(builder, settings, report); break;
		case Archetype::MachineGun: buildMachineGun(builder, settings, report); break;
		case Archetype::Shotgun: buildShotgun(builder, settings, report); break;
		case Archetype::BigBall: buildBigBall(builder, settings, report); break;
		case Archetype::LazerBasic: buildLazerBasic(builder, settings, report); break;
		case Archetype::LazerMachineGun: buildLazerMachineGun(builder, settings, report); break;
		case Archetype::LazerDeletor: buildLazerDeletor(builder, settings, report); break;
		case Archetype::LazerShotgun: buildLazerShotgun(builder, settings, report); break;
		case Archetype::MissileBasic: buildMissileBasic(builder, settings, report); break;
		case Archetype::Swarm: buildSwarm(builder, settings, report); break;
		case Archetype::Torpedo: buildTorpedo(builder, settings, report); break;
		case Archetype::Nuke: buildNuke(builder, settings, report); break;
		case Archetype::MissileSniper: buildMissileSniper(builder, settings, report); break;
		case Archetype::Flares: buildFlares(builder, settings, report); break;
	}

	float maxRadiusSq = 0.0f;
	float maxHeight = 0.0f;
	for (const Point3& p : builder.mesh.positions) {
		maxRadiusSq = std::max(maxRadiusSq, p.x * p.x + p.z * p.z);
		maxHeight = std::max(maxHeight, p.y);
	}
	report.boundingRadius = std::sqrt(maxRadiusSq);
	report.boundingHeight = maxHeight;
	report.vertexCount = builder.mesh.positions.size();
	report.triangleCount = builder.mesh.triangles.size();

	PbrAtlas atlas = generatePbrTextureSet(settings.textureWidth, settings.textureHeight, settings.archetype);
	GeneratedTurret result;
	result.asset.mesh = std::move(builder.mesh);
	result.asset.texture = std::move(atlas.albedo);
	result.asset.normalMap = std::move(atlas.normal);
	result.asset.metalnessMap = std::move(atlas.metalness);
	result.asset.roughnessMap = std::move(atlas.roughness);
	result.asset.aoMap = std::move(atlas.ao);
	result.report = report;
	return result;
}

} // namespace gen_model::turret
