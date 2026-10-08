#include "turret_generator.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace {
	using namespace gen_model::gen_types;

	struct UvRect {
		float u0 = 0.0f;
		float v0 = 0.0f;
		float u1 = 1.0f;
		float v1 = 1.0f;
	};

	constexpr UvRect UV_BASE{0.05f, 0.05f, 0.45f, 0.45f};
	constexpr UvRect UV_BODY{0.55f, 0.05f, 0.95f, 0.45f};
	constexpr UvRect UV_BARREL{0.05f, 0.55f, 0.45f, 0.72f};
	constexpr UvRect UV_DETAIL{0.55f, 0.55f, 0.95f, 0.95f};
	constexpr UvRect UV_BORE{0.05f, 0.82f, 0.20f, 0.95f};
	constexpr UvRect UV_CONDUIT{0.24f, 0.78f, 0.46f, 0.95f};

	float vectorLength(Point3 p) {
		return std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
	}

	class MeshBuilder {
	public:
		MeshData mesh;

		int addVertex(Point3 pos, Point2 uv, Point3 norm) {
			const int index = static_cast<int>(mesh.positions.size());
			mesh.positions.push_back(pos);
			mesh.texcoords.push_back(uv);
			mesh.normals.push_back(normalize(norm));
			return index;
		}

		void addTriangle(int i0, int i1, int i2) {
			mesh.triangles.push_back(Triangle{
				std::array<int, 3>{i0, i1, i2},
				std::array<int, 3>{i0, i1, i2},
				std::array<int, 3>{i0, i1, i2}
			});
		}

		void addQuad(Point3 p0, Point3 p1, Point3 p2, Point3 p3, UvRect uv, Point3 normal) {
			const int i0 = addVertex(p0, Point2{uv.u0, uv.v0}, normal);
			const int i1 = addVertex(p1, Point2{uv.u1, uv.v0}, normal);
			const int i2 = addVertex(p2, Point2{uv.u1, uv.v1}, normal);
			const int i3 = addVertex(p3, Point2{uv.u0, uv.v1}, normal);

			addTriangle(i0, i1, i2);
			addTriangle(i0, i2, i3);
		}

		void addBox(Point3 center, Point3 halfSize, UvRect uv) {
			const float minX = center.x - halfSize.x;
			const float maxX = center.x + halfSize.x;
			const float minY = center.y - halfSize.y;
			const float maxY = center.y + halfSize.y;
			const float minZ = center.z - halfSize.z;
			const float maxZ = center.z + halfSize.z;

			// Front (+Z)
			addQuad({minX, minY, maxZ}, {maxX, minY, maxZ}, {maxX, maxY, maxZ}, {minX, maxY, maxZ}, uv, {0, 0, 1});
			// Back (-Z)
			addQuad({maxX, minY, minZ}, {minX, minY, minZ}, {minX, maxY, minZ}, {maxX, maxY, minZ}, uv, {0, 0, -1});
			// Top (+Y)
			addQuad({minX, maxY, maxZ}, {maxX, maxY, maxZ}, {maxX, maxY, minZ}, {minX, maxY, minZ}, uv, {0, 1, 0});
			// Bottom (-Y)
			addQuad({minX, minY, minZ}, {maxX, minY, minZ}, {maxX, minY, maxZ}, {minX, minY, maxZ}, uv, {0, -1, 0});
			// Right (+X)
			addQuad({maxX, minY, maxZ}, {maxX, minY, minZ}, {maxX, maxY, minZ}, {maxX, maxY, maxZ}, uv, {1, 0, 0});
			// Left (-X)
			addQuad({minX, minY, minZ}, {minX, minY, maxZ}, {minX, maxY, maxZ}, {minX, maxY, minZ}, uv, {-1, 0, 0});
		}

		void addCylinder(Point3 bottom, Point3 top, float rBottom, float rTop, int segments, UvRect uv, bool capBottom = true, bool capTop = true) {
			if (segments < 3)
				return;
			const Point3 axis = top - bottom;
			const float height = vectorLength(axis);
			if (height < 1e-6f)
				return;
			const Point3 dir = normalize(axis);
			const Point3 helper = (std::abs(dir.y) < 0.9f) ? Point3{0.0f, 1.0f, 0.0f} : Point3{1.0f, 0.0f, 0.0f};
			const Point3 uAxis = normalize(cross(dir, helper));
			const Point3 vAxis = normalize(cross(dir, uAxis));

			std::vector<int> bIndices;
			std::vector<int> tIndices;
			bIndices.reserve(segments);
			tIndices.reserve(segments);

			for (int i = 0; i < segments; ++i) {
				const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(segments);
				const float cosA = std::cos(angle);
				const float sinA = std::sin(angle);

				const Point3 radial = uAxis * cosA + vAxis * sinA;
				const Point3 pBottom = bottom + radial * rBottom;
				const Point3 pTop = top + radial * rTop;

				const float u = uv.u0 + (uv.u1 - uv.u0) * (static_cast<float>(i) / static_cast<float>(segments));
				bIndices.push_back(addVertex(pBottom, Point2{u, uv.v0}, radial));
				tIndices.push_back(addVertex(pTop, Point2{u, uv.v1}, radial));
			}

			for (int i = 0; i < segments; ++i) {
				const int next = (i + 1) % segments;
				addTriangle(bIndices[i], bIndices[next], tIndices[next]);
				addTriangle(bIndices[i], tIndices[next], tIndices[i]);
			}

			if (capBottom) {
				const int centerIdx = addVertex(bottom, Point2{(uv.u0 + uv.u1) * 0.5f, uv.v0}, dir * -1.0f);
				for (int i = 0; i < segments; ++i) {
					const int next = (i + 1) % segments;
					addTriangle(centerIdx, bIndices[next], bIndices[i]);
				}
			}

			if (capTop) {
				const int centerIdx = addVertex(top, Point2{(uv.u0 + uv.u1) * 0.5f, uv.v1}, dir);
				for (int i = 0; i < segments; ++i) {
					const int next = (i + 1) % segments;
					addTriangle(centerIdx, tIndices[i], tIndices[next]);
				}
			}
		}

		void addMuzzleBore(Point3 muzzleEnd, Point3 dir, float rOuter, float rBore, float boreDepth, int segments, UvRect rimUv, UvRect boreUv) {
			if (segments < 3 || rBore <= 0.0f || rBore >= rOuter || boreDepth <= 0.0f)
				return;
			const Point3 axis = normalize(dir);
			const Point3 helper = (std::abs(axis.y) < 0.9f) ? Point3{0.0f, 1.0f, 0.0f} : Point3{1.0f, 0.0f, 0.0f};
			const Point3 uAxis = normalize(cross(axis, helper));
			const Point3 vAxis = normalize(cross(axis, uAxis));

			std::vector<int> rimOuterIndices;
			std::vector<int> rimInnerIndices;
			std::vector<int> boreWallFrontIndices;
			std::vector<int> boreWallBackIndices;
			rimOuterIndices.reserve(segments);
			rimInnerIndices.reserve(segments);
			boreWallFrontIndices.reserve(segments);
			boreWallBackIndices.reserve(segments);

			const Point3 boreBottom = muzzleEnd - axis * boreDepth;

			for (int i = 0; i < segments; ++i) {
				const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(segments);
				const float cosA = std::cos(angle);
				const float sinA = std::sin(angle);
				const Point3 radial = uAxis * cosA + vAxis * sinA;
				const float uFraction = static_cast<float>(i) / static_cast<float>(segments);

				// Annular crown rim (Z = muzzleEnd, normal = +axis)
				const Point3 pRimOuter = muzzleEnd + radial * rOuter;
				const Point3 pRimInner = muzzleEnd + radial * rBore;
				const float rimU = rimUv.u0 + (rimUv.u1 - rimUv.u0) * uFraction;
				rimOuterIndices.push_back(addVertex(pRimOuter, Point2{rimU, rimUv.v1}, axis));
				rimInnerIndices.push_back(addVertex(pRimInner, Point2{rimU, rimUv.v0}, axis));

				// Interior bore tube (normal = -radial pointing inward)
				const Point3 pBoreFront = muzzleEnd + radial * rBore;
				const Point3 pBoreBack = boreBottom + radial * rBore;
				const float boreU = boreUv.u0 + (boreUv.u1 - boreUv.u0) * uFraction;
				boreWallFrontIndices.push_back(addVertex(pBoreFront, Point2{boreU, boreUv.v0}, radial * -1.0f));
				boreWallBackIndices.push_back(addVertex(pBoreBack, Point2{boreU, boreUv.v1}, radial * -1.0f));
			}

			// Triangulate annular crown rim
			for (int i = 0; i < segments; ++i) {
				const int next = (i + 1) % segments;
				addTriangle(rimOuterIndices[i], rimOuterIndices[next], rimInnerIndices[next]);
				addTriangle(rimOuterIndices[i], rimInnerIndices[next], rimInnerIndices[i]);
			}

			// Triangulate interior bore wall (inward winding)
			for (int i = 0; i < segments; ++i) {
				const int next = (i + 1) % segments;
				addTriangle(boreWallBackIndices[i], boreWallFrontIndices[next], boreWallBackIndices[next]);
				addTriangle(boreWallBackIndices[i], boreWallFrontIndices[i], boreWallFrontIndices[next]);
			}

			// Triangulate bore bottom cap (normal = +axis)
			const int centerIdx = addVertex(boreBottom, Point2{(boreUv.u0 + boreUv.u1) * 0.5f, boreUv.v1}, axis);
			for (int i = 0; i < segments; ++i) {
				const int next = (i + 1) % segments;
				addTriangle(centerIdx, boreWallBackIndices[i], boreWallBackIndices[next]);
			}
		}

		void addSphere(Point3 center, float radius, int rings, int sectors, UvRect uv) {
			if (rings < 3 || sectors < 3 || radius <= 0.0f)
				return;
			const int baseIndex = static_cast<int>(mesh.positions.size());
			for (int r = 0; r <= rings; ++r) {
				const float phi = std::numbers::pi_v<float> * static_cast<float>(r) / static_cast<float>(rings);
				const float sinPhi = std::sin(phi);
				const float cosPhi = std::cos(phi);
				const float v = uv.v0 + (uv.v1 - uv.v0) * (static_cast<float>(r) / static_cast<float>(rings));
				for (int s = 0; s <= sectors; ++s) {
					const float theta = 2.0f * std::numbers::pi_v<float> * static_cast<float>(s) / static_cast<float>(sectors);
					const float sinTheta = std::sin(theta);
					const float cosTheta = std::cos(theta);
					const float u = uv.u0 + (uv.u1 - uv.u0) * (static_cast<float>(s) / static_cast<float>(sectors));
					const Point3 normal{sinPhi * sinTheta, cosPhi, sinPhi * cosTheta};
					const Point3 pos = center + normal * radius;
					addVertex(pos, Point2{u, v}, normal);
				}
			}
			for (int r = 0; r < rings; ++r) {
				for (int s = 0; s < sectors; ++s) {
					const int cur = baseIndex + r * (sectors + 1) + s;
					const int next = cur + (sectors + 1);
					if (r == 0) {
						addTriangle(cur, next, next + 1);
					} else if (r == rings - 1) {
						addTriangle(cur, next, cur + 1);
					} else {
						addTriangle(cur, next, cur + 1);
						addTriangle(cur + 1, next, next + 1);
					}
				}
			}
		}
	};

	void buildPivotBallWithDetails(MeshBuilder& builder, float sphereRadius) {
		// Rule 1 & 2 Contract: Main armor pivot sphere at origin (0, 0, 0), radius 1.0f
		builder.addSphere(Point3{0.0f, 0.0f, 0.0f}, sphereRadius, 10, 14, UV_BASE);

		const float gap = 0.055f;

		// Side Trunnion Armor Cheeks (Port & Starboard): Cradles the sphere at |X| >= sphereRadius + gap
		const float cheekW = sphereRadius * 0.16f;
		const float cheekH = sphereRadius * 0.42f;
		const float cheekL = sphereRadius * 0.72f;
		const float cheekX = sphereRadius + gap + cheekW * 0.5f;
		const Point3 cheekLeftCenter{-cheekX, sphereRadius * 0.06f, -sphereRadius * 0.04f};
		const Point3 cheekRightCenter{cheekX, sphereRadius * 0.06f, -sphereRadius * 0.04f};
		builder.addBox(cheekLeftCenter, Point3{cheekW * 0.5f, cheekH * 0.5f, cheekL * 0.5f}, UV_BODY);
		builder.addBox(cheekRightCenter, Point3{cheekW * 0.5f, cheekH * 0.5f, cheekL * 0.5f}, UV_BODY);

		// Heavy circular trunnion pivot hub caps on outer faces of cheeks
		const float hubR = sphereRadius * 0.32f;
		const float hubInnerX = cheekX + cheekW * 0.5f + gap;
		const float hubOuterX = hubInnerX + sphereRadius * 0.09f;
		const Point3 hubLeftInner{-hubInnerX, sphereRadius * 0.06f, -sphereRadius * 0.04f};
		const Point3 hubLeftOuter{-hubOuterX, sphereRadius * 0.06f, -sphereRadius * 0.04f};
		const Point3 hubRightInner{hubInnerX, sphereRadius * 0.06f, -sphereRadius * 0.04f};
		const Point3 hubRightOuter{hubOuterX, sphereRadius * 0.06f, -sphereRadius * 0.04f};
		builder.addCylinder(hubLeftInner, hubLeftOuter, hubR, hubR, 12, UV_DETAIL, false, true);
		builder.addCylinder(hubRightInner, hubRightOuter, hubR, hubR, 12, UV_DETAIL, false, true);

		// Glowing neon indicator hubs on trunnions
		const float neonInnerX = hubOuterX + gap;
		const float neonOuterX = neonInnerX + sphereRadius * 0.02f;
		const Point3 neonHubL1{-neonInnerX, sphereRadius * 0.06f, -sphereRadius * 0.04f};
		const Point3 neonHubL2{-neonOuterX, sphereRadius * 0.06f, -sphereRadius * 0.04f};
		const Point3 neonHubR1{neonInnerX, sphereRadius * 0.06f, -sphereRadius * 0.04f};
		const Point3 neonHubR2{neonOuterX, sphereRadius * 0.06f, -sphereRadius * 0.04f};
		builder.addCylinder(neonHubL1, neonHubL2, hubR * 0.55f, hubR * 0.55f, 10, UV_CONDUIT, false, true);
		builder.addCylinder(neonHubR1, neonHubR2, hubR * 0.55f, hubR * 0.55f, 10, UV_CONDUIT, false, true);

		// BackOfGun (-Z): Substantial rear breech & generator housing at Z <= -sphereRadius - gap
		const float breechW = sphereRadius * 1.12f;
		const float breechH = sphereRadius * 0.86f;
		const float breechL = sphereRadius * 0.80f;
		const float breechZ = -sphereRadius - gap - breechL * 0.5f;
		const Point3 breechCenter{0.0f, sphereRadius * 0.10f, breechZ};
		builder.addBox(breechCenter, Point3{breechW * 0.5f, breechH * 0.5f, breechL * 0.5f}, UV_BODY);

		// Dual rear battery/capacitor sponsons flanking breech
		const float sponsonW = sphereRadius * 0.22f;
		const float sponsonH = sphereRadius * 0.68f;
		const float sponsonL = sphereRadius * 0.74f;
		const float sponX = breechW * 0.5f + gap + sponsonW * 0.5f;
		const Point3 sponLeftCenter{-sponX, sphereRadius * 0.10f, breechZ};
		const Point3 sponRightCenter{sponX, sphereRadius * 0.10f, breechZ};
		builder.addBox(sponLeftCenter, Point3{sponsonW * 0.5f, sponsonH * 0.5f, sponsonL * 0.5f}, UV_DETAIL);
		builder.addBox(sponRightCenter, Point3{sponsonW * 0.5f, sponsonH * 0.5f, sponsonL * 0.5f}, UV_DETAIL);

		// Top radiator heat sink ribs with illuminated conduit channels on breech
		const float ribY = breechCenter.y + breechH * 0.5f + gap + sphereRadius * 0.05f;
		const Point3 ribCenter{0.0f, ribY, breechCenter.z};
		builder.addBox(ribCenter, Point3{breechW * 0.35f, sphereRadius * 0.05f, breechL * 0.38f}, UV_CONDUIT);

		// Twin rear exhaust dump nozzles
		const float exhaustR = sphereRadius * 0.17f;
		const float exhaustStartZ = breechCenter.z - breechL * 0.5f - gap;
		const float exhaustEndZ = exhaustStartZ - sphereRadius * 0.25f;
		const Point3 exLStart{-breechW * 0.26f, sphereRadius * 0.10f, exhaustStartZ};
		const Point3 exLEnd{-breechW * 0.26f, sphereRadius * 0.10f, exhaustEndZ};
		const Point3 exRStart{breechW * 0.26f, sphereRadius * 0.10f, exhaustStartZ};
		const Point3 exREnd{breechW * 0.26f, sphereRadius * 0.10f, exhaustEndZ};
		builder.addCylinder(exLEnd, exLStart, exhaustR, exhaustR, 10, UV_DETAIL, true, false);
		builder.addCylinder(exREnd, exRStart, exhaustR, exhaustR, 10, UV_DETAIL, true, false);
	}

	void buildBasicShooter(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.055f;

		buildPivotBallWithDetails(builder, bRad);

		// FrontOfGun (+Z): Chunky armored mantlet receiver cowl starting at Z = bRad + gap
		const float mantletW = bRad * 1.24f;
		const float mantletH = bRad * 0.98f;
		const float mantletL = bRad * 0.62f;
		const float mantletZ = bRad + gap + mantletL * 0.5f;
		const Point3 mantletCenter{0.0f, bRad * 0.06f, mantletZ};
		builder.addBox(mantletCenter, Point3{mantletW * 0.5f, mantletH * 0.5f, mantletL * 0.5f}, UV_BODY);

		// Heavy trunnion bushing collar starting at mantlet front face
		const float barrelR = settings.barrelRadius;
		const float barrelLen = settings.barrelLength;
		const float collarStartZ = mantletZ + mantletL * 0.5f + gap;
		const float collarLen = bRad * 0.28f;
		const float collarEndZ = collarStartZ + collarLen;
		builder.addCylinder(Point3{0.0f, 0.0f, collarStartZ}, Point3{0.0f, 0.0f, collarEndZ}, barrelR * 1.70f, barrelR * 1.55f, 14, UV_DETAIL, false, true);

		// Stepped shroud enclosing the base of the elongated barrel
		const float shroudLen = barrelLen * 0.28f;
		const float shroudStartZ = collarEndZ + gap;
		const float shroudEndZ = shroudStartZ + shroudLen;
		const Point3 shroudCenter{0.0f, 0.0f, shroudStartZ + shroudLen * 0.5f};
		builder.addBox(shroudCenter, Point3{barrelR * 1.35f, barrelR * 1.15f, shroudLen * 0.5f}, UV_BODY);

		// Longitudinal energy rails running along top & bottom of shroud
		const float railY = barrelR * 1.15f + gap + barrelR * 0.07f;
		const Point3 railTopCenter{0.0f, railY, shroudCenter.z};
		const Point3 railBottomCenter{0.0f, -railY, shroudCenter.z};
		builder.addBox(railTopCenter, Point3{barrelR * 0.26f, barrelR * 0.07f, shroudLen * 0.48f}, UV_CONDUIT);
		builder.addBox(railBottomCenter, Point3{barrelR * 0.26f, barrelR * 0.07f, shroudLen * 0.48f}, UV_CONDUIT);

		// Dual heavy hydraulic recoil pistons flanking the shroud
		const float pistonR = barrelR * 0.30f;
		const float pistonOffset = barrelR * 1.70f + gap + pistonR;
		const Point3 pLeftStart{-pistonOffset, 0.0f, collarStartZ};
		const Point3 pLeftEnd{-pistonOffset, 0.0f, shroudStartZ + shroudLen * 0.85f};
		const Point3 pRightStart{pistonOffset, 0.0f, collarStartZ};
		const Point3 pRightEnd{pistonOffset, 0.0f, shroudStartZ + shroudLen * 0.85f};
		builder.addCylinder(pLeftStart, pLeftEnd, pistonR, pistonR, 10, UV_DETAIL, true, true);
		builder.addCylinder(pRightStart, pRightEnd, pistonR, pistonR, 10, UV_DETAIL, true, true);

		// Sleek elongated main barrel tube (centered at X=0, Y=0)
		const float barrelCoreStart = shroudEndZ + gap;
		const float barrelEndZ = collarStartZ + barrelLen;
		const float brakeLen = barrelLen * 0.10f;
		const Point3 barrelCoreStartPt{0.0f, 0.0f, barrelCoreStart};
		const Point3 barrelCoreEndPt{0.0f, 0.0f, barrelEndZ - brakeLen - gap};
		builder.addCylinder(barrelCoreStartPt, barrelCoreEndPt, barrelR, barrelR, 14, UV_BARREL, false, false);

		// Cylindrical heavy muzzle brake with glowing emitter ring & prominent deep bore
		const Point3 brakeStartPt{0.0f, 0.0f, barrelEndZ - brakeLen};
		const Point3 brakeEndPt{0.0f, 0.0f, barrelEndZ};
		builder.addCylinder(brakeStartPt, brakeEndPt, barrelR * 1.40f, barrelR * 1.36f, 14, UV_DETAIL, false, false);

		// Illuminated conduit ring encircling muzzle brake (radius clearance >= gap + 0.01f)
		const Point3 emitterRingStart{0.0f, 0.0f, barrelEndZ - brakeLen * 0.70f};
		const Point3 emitterRingEnd{0.0f, 0.0f, barrelEndZ - brakeLen * 0.30f};
		const float emitterRingR = barrelR * 1.40f + gap + 0.01f;
		builder.addCylinder(emitterRingStart, emitterRingEnd, emitterRingR, emitterRingR, 14, UV_CONDUIT, false, false);

		builder.addMuzzleBore(brakeEndPt, Point3{0.0f, 0.0f, 1.0f}, barrelR * 1.36f, barrelR * 0.72f, barrelLen * 0.25f, 14, UV_DETAIL, UV_BORE);

		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, barrelEndZ};
	}

	void buildHeavyMgRifle(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.055f;

		buildPivotBallWithDetails(builder, bRad);

		// FrontOfGun (+Z): Heavy precision rifle receiver block starting at Z = bRad + gap
		const float recW = bRad * 1.10f;
		const float recH = bRad * 0.92f;
		const float recL = bRad * 0.88f;
		const float recZ = bRad + gap + recL * 0.5f;
		const Point3 recCenter{0.0f, bRad * 0.08f, recZ};
		builder.addBox(recCenter, Point3{recW * 0.5f, recH * 0.5f, recL * 0.5f}, UV_BODY);

		// Port-side rotary ammunition drum
		const float drumRadius = bRad * 0.52f;
		const float drumThickness = bRad * 0.32f;
		const float chuteLen = bRad * 0.16f;
		const float drumX = -recW * 0.5f - gap - chuteLen - gap - drumThickness * 0.5f;
		const Point3 drumCenter{drumX, bRad * 0.04f, recCenter.z - recL * 0.10f};
		const Point3 drumA{drumCenter.x - drumThickness * 0.5f, drumCenter.y, drumCenter.z};
		const Point3 drumB{drumCenter.x + drumThickness * 0.5f, drumCenter.y, drumCenter.z};
		builder.addCylinder(drumA, drumB, drumRadius, drumRadius, 14, UV_DETAIL, true, true);

		// Ammo feed chute bridging drum to receiver
		const float chuteCenterX = -recW * 0.5f - gap - chuteLen * 0.5f;
		const Point3 chuteCenter{chuteCenterX, bRad * 0.04f, recCenter.z - recL * 0.05f};
		builder.addBox(chuteCenter, Point3{(chuteLen - 2.0f * gap) * 0.5f, bRad * 0.18f, bRad * 0.22f}, UV_DETAIL);

		// Starboard auxiliary power cell
		const float cellX = recW * 0.5f + gap + bRad * 0.14f;
		const Point3 cellCenter{cellX, bRad * 0.08f, recCenter.z};
		builder.addBox(cellCenter, Point3{bRad * 0.14f, bRad * 0.32f, bRad * 0.35f}, UV_BODY);
		const Point3 cellNeonCenter{cellCenter.x + bRad * 0.14f + gap + bRad * 0.02f, cellCenter.y, cellCenter.z};
		builder.addBox(cellNeonCenter, Point3{bRad * 0.02f, bRad * 0.22f, bRad * 0.25f}, UV_CONDUIT);

		// Firing port collar centered at X=0, Y=0
		const float barrelR = settings.barrelRadius;
		const float barrelLen = settings.barrelLength;
		const float barrelStartZ = recZ + recL * 0.5f + gap;
		const float portEndZ = barrelStartZ + bRad * 0.22f;
		builder.addCylinder(Point3{0.0f, 0.0f, barrelStartZ}, Point3{0.0f, 0.0f, portEndZ}, barrelR * 1.70f, barrelR * 1.55f, 14, UV_DETAIL, false, true);

		// Heavy perforated cylindrical thermal cooling shroud (covers first section of barrel)
		const float shroudLen = barrelLen * 0.44f;
		const float shroudR = barrelR * 1.62f;
		const Point3 shroudStart{0.0f, 0.0f, portEndZ + gap};
		const Point3 shroudEnd{0.0f, 0.0f, portEndZ + gap + shroudLen};
		builder.addCylinder(shroudStart, shroudEnd, shroudR, shroudR * 0.94f, 14, UV_BODY, false, true);

		// Longitudinal cyan energy conduit rails running atop and below cooling shroud
		const float spineY = shroudR + gap + barrelR * 0.08f;
		const Point3 spineCenter{0.0f, spineY, portEndZ + gap + shroudLen * 0.5f};
		const Point3 bellyCenter{0.0f, -spineY, portEndZ + gap + shroudLen * 0.5f};
		builder.addBox(spineCenter, Point3{barrelR * 0.24f, barrelR * 0.08f, shroudLen * 0.46f}, UV_CONDUIT);
		builder.addBox(bellyCenter, Point3{barrelR * 0.24f, barrelR * 0.08f, shroudLen * 0.46f}, UV_CONDUIT);

		// Long exposed fluted sniper barrel extending out of shroud
		const float barrelEndZ = barrelStartZ + barrelLen;
		const Point3 innerBarrelStart{0.0f, 0.0f, shroudEnd.z + gap};
		const Point3 innerBarrelEnd{0.0f, 0.0f, barrelEndZ - barrelLen * 0.08f - gap};
		builder.addCylinder(innerBarrelStart, innerBarrelEnd, barrelR, barrelR, 14, UV_BARREL, false, false);

		// Stepped cylindrical double-baffle muzzle brake (unobscured, unclipped)
		const Point3 brakeStart{0.0f, 0.0f, barrelEndZ - barrelLen * 0.08f};
		const Point3 brakeMid{0.0f, 0.0f, barrelEndZ - barrelLen * 0.04f};
		const Point3 brakeEnd{0.0f, 0.0f, barrelEndZ};
		builder.addCylinder(brakeStart, brakeMid, barrelR * 1.40f, barrelR * 1.36f, 14, UV_DETAIL, false, false);
		builder.addCylinder(brakeMid, brakeEnd, barrelR * 1.36f, barrelR * 1.32f, 14, UV_DETAIL, false, false);

		// Neon cyan accent ring between brake baffles (radius clearance >= gap + 0.01f)
		const float mgRingR = barrelR * 1.40f + gap + 0.01f;
		builder.addCylinder(brakeMid - Point3{0, 0, barrelLen * 0.01f}, brakeMid + Point3{0, 0, barrelLen * 0.01f}, mgRingR, mgRingR, 14, UV_CONDUIT, false, false);

		// Prominent, 100% visible deep circular bore cavity
		builder.addMuzzleBore(brakeEnd, Point3{0.0f, 0.0f, 1.0f}, barrelR * 1.32f, barrelR * 0.72f, barrelLen * 0.22f, 14, UV_DETAIL, UV_BORE);

		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, barrelEndZ};
	}

	void buildSniper(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.055f;

		buildPivotBallWithDetails(builder, bRad);

		const float recW = bRad * 1.15f;
		const float recH = bRad * 0.92f;
		const float recL = bRad * 0.85f;
		const float recZ = bRad + gap + recL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.06f, recZ}, Point3{recW * 0.5f, recH * 0.5f, recL * 0.5f}, UV_BODY);

		const float barrelLen = settings.barrelLength > 5.0f ? settings.barrelLength : 6.80f;
		const float collarStartZ = recZ + recL * 0.5f + gap;
		const float collarLen = bRad * 0.25f;
		builder.addCylinder(Point3{0.0f, 0.0f, collarStartZ}, Point3{0.0f, 0.0f, collarStartZ + collarLen}, 0.52f, 0.46f, 14, UV_DETAIL, false, true);

		// Precision Linear Accelerator Rail Guide (Top & Bottom beams)
		const float railStartZ = collarStartZ + collarLen + gap;
		const float brakeLen = barrelLen * 0.08f;
		const float railEndZ = collarStartZ + barrelLen - brakeLen - gap;
		const float railLen = railEndZ - railStartZ;
		const float railCenterZ = railStartZ + railLen * 0.5f;

		const float beamY = 0.22f;
		builder.addBox(Point3{0.0f, beamY, railCenterZ}, Point3{0.14f, 0.08f, railLen * 0.5f}, UV_BARREL);
		builder.addBox(Point3{0.0f, -beamY, railCenterZ}, Point3{0.14f, 0.08f, railLen * 0.5f}, UV_BARREL);

		// Top illuminated cyan guide rail
		const float topNeonY = beamY + 0.08f + gap + 0.03f;
		builder.addBox(Point3{0.0f, topNeonY, railCenterZ}, Point3{0.07f, 0.03f, railLen * 0.48f}, UV_CONDUIT);

		// Side magnetic capacitor banks
		const float capX = 0.14f + gap + 0.08f;
		builder.addBox(Point3{-capX, 0.0f, railStartZ + railLen * 0.35f}, Point3{0.08f, 0.18f, railLen * 0.25f}, UV_DETAIL);
		builder.addBox(Point3{capX, 0.0f, railStartZ + railLen * 0.35f}, Point3{0.08f, 0.18f, railLen * 0.25f}, UV_DETAIL);

		// Precision Collimator Tip Ring & Bore
		const float muzzleZ = collarStartZ + barrelLen;
		const Point3 colStart{0.0f, 0.0f, muzzleZ - brakeLen};
		const Point3 colEnd{0.0f, 0.0f, muzzleZ};
		builder.addCylinder(colStart, colEnd, 0.46f, 0.42f, 14, UV_DETAIL, false, false);
		const float colRingR = 0.46f + gap + 0.01f;
		builder.addCylinder(colStart + Point3{0, 0, brakeLen * 0.25f}, colEnd - Point3{0, 0, brakeLen * 0.25f}, colRingR, colRingR, 14, UV_CONDUIT, false, false);
		builder.addMuzzleBore(colEnd, Point3{0.0f, 0.0f, 1.0f}, 0.42f, 0.24f, brakeLen * 0.70f, 14, UV_DETAIL, UV_BORE);

		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildBurstSniper(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.055f;

		buildPivotBallWithDetails(builder, bRad);

		const float recW = bRad * 1.20f;
		const float recH = bRad * 0.95f;
		const float recL = bRad * 0.90f;
		const float recZ = bRad + gap + recL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.06f, recZ}, Point3{recW * 0.5f, recH * 0.5f, recL * 0.5f}, UV_BODY);

		const float barrelLen = 5.80f;
		const float railStartZ = recZ + recL * 0.5f + gap;
		const float brakeLen = barrelLen * 0.08f;
		const float railEndZ = railStartZ + barrelLen - brakeLen - gap;
		const float railLen = railEndZ - railStartZ;
		const float railCenterZ = railStartZ + railLen * 0.5f;

		// Central pulse chamber core
		const float coreLen = railLen * 0.50f;
		builder.addCylinder(Point3{0.0f, 0.0f, railStartZ}, Point3{0.0f, 0.0f, railStartZ + coreLen}, 0.24f, 0.22f, 12, UV_DETAIL, false, true);

		// Quad-Rail Precision Cage (Top, Bottom, Left, Right at radius 0.38f)
		const float rOffset = 0.38f;
		builder.addBox(Point3{0.0f, rOffset, railCenterZ}, Point3{0.08f, 0.06f, railLen * 0.5f}, UV_BARREL);
		builder.addBox(Point3{0.0f, -rOffset, railCenterZ}, Point3{0.08f, 0.06f, railLen * 0.5f}, UV_BARREL);
		builder.addBox(Point3{-rOffset, 0.0f, railCenterZ}, Point3{0.06f, 0.08f, railLen * 0.5f}, UV_BARREL);
		builder.addBox(Point3{rOffset, 0.0f, railCenterZ}, Point3{0.06f, 0.08f, railLen * 0.5f}, UV_BARREL);

		// Quad focal collar at tip
		const float muzzleZ = railStartZ + barrelLen;
		const Point3 tipStart{0.0f, 0.0f, muzzleZ - brakeLen};
		const Point3 tipEnd{0.0f, 0.0f, muzzleZ};
		builder.addCylinder(tipStart, tipEnd, 0.50f, 0.46f, 14, UV_DETAIL, false, false);
		const float tipRingR = 0.50f + gap + 0.01f;
		builder.addCylinder(tipStart + Point3{0, 0, brakeLen * 0.25f}, tipEnd - Point3{0, 0, brakeLen * 0.25f}, tipRingR, tipRingR, 14, UV_CONDUIT, false, false);
		builder.addMuzzleBore(tipEnd, Point3{0.0f, 0.0f, 1.0f}, 0.46f, 0.28f, brakeLen * 0.70f, 14, UV_DETAIL, UV_BORE);

		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildMachineGun(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.065f;

		buildPivotBallWithDetails(builder, bRad);

		const float recW = bRad * 1.15f;
		const float recH = bRad * 0.92f;
		const float recL = bRad * 0.88f;
		const float recZ = bRad + gap + recL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.06f, recZ}, Point3{recW * 0.5f, recH * 0.5f, recL * 0.5f}, UV_BODY);

		// Port-side rotary ammunition drum & feed chute
		const float drumRadius = bRad * 0.48f;
		const float drumThickness = bRad * 0.30f;
		const float chuteLen = bRad * 0.16f;
		const float drumX = -recW * 0.5f - gap - chuteLen - gap - drumThickness * 0.5f;
		const Point3 drumCenter{drumX, bRad * 0.04f, recZ - recL * 0.10f};
		builder.addCylinder(drumCenter - Point3{drumThickness * 0.5f, 0, 0}, drumCenter + Point3{drumThickness * 0.5f, 0, 0}, drumRadius, drumRadius, 14, UV_DETAIL, true, true);
		builder.addBox(Point3{-recW * 0.5f - gap - chuteLen * 0.5f, bRad * 0.04f, recZ - recL * 0.05f}, Point3{(chuteLen - gap) * 0.5f, bRad * 0.16f, bRad * 0.20f}, UV_DETAIL);

		// 6-Barrel Hexagonal Gatling Minigun Cluster (Segmented around mid clamp to eliminate intersections)
		const float barrelLen = 5.20f;
		const float barrelStartZ = recZ + recL * 0.5f + gap;
		const float brakeLen = barrelLen * 0.08f;
		const float barrelEndZ = barrelStartZ + barrelLen - brakeLen - gap * 2.0f - 0.14f;
		const float clusterRadius = 0.28f;
		Point3 barrelOffsets[6];
		for (int i = 0; i < 6; ++i) {
			const float angle = static_cast<float>(i) * (3.14159265f / 3.0f);
			barrelOffsets[i] = Point3{std::cos(angle) * clusterRadius, 0.04f + std::sin(angle) * clusterRadius, 0.0f};
		}

		const float midZ = (barrelStartZ + barrelEndZ) * 0.5f;
		const float clampW = 0.58f;
		const float clampH = 0.58f;
		const float clampL = 0.22f;
		const float rearBarrelEnd = midZ - clampL * 0.5f - gap;
		const float frontBarrelStart = midZ + clampL * 0.5f + gap;

		for (int i = 0; i < 6; ++i) {
			const Point3 rStart{barrelOffsets[i].x, barrelOffsets[i].y, barrelStartZ};
			const Point3 rEnd{barrelOffsets[i].x, barrelOffsets[i].y, rearBarrelEnd};
			builder.addCylinder(rStart, rEnd, 0.09f, 0.09f, 10, UV_BARREL, false, false);

			const Point3 fStart{barrelOffsets[i].x, barrelOffsets[i].y, frontBarrelStart};
			const Point3 fEnd{barrelOffsets[i].x, barrelOffsets[i].y, barrelEndZ};
			builder.addCylinder(fStart, fEnd, 0.09f, 0.09f, 10, UV_BARREL, false, false);
		}

		// Prominent mid-span clamp bracket enclosing cluster between barrel segments
		builder.addBox(Point3{0.0f, 0.04f, midZ}, Point3{clampW * 0.5f, clampH * 0.5f, clampL * 0.5f}, UV_BODY);

		// Front alignment ring & 6 Muzzle crowns with recessed bores
		const float ringStartZ = barrelEndZ + gap;
		const float ringLen = 0.14f;
		const float ringEndZ = ringStartZ + ringLen;
		builder.addCylinder(Point3{0.0f, 0.04f, ringStartZ}, Point3{0.0f, 0.04f, ringEndZ}, clusterRadius + 0.12f, clusterRadius + 0.12f, 16, UV_BODY, false, false);

		const float muzzleStartZ = ringEndZ + gap;
		const float muzzleZ = muzzleStartZ + brakeLen;
		for (int i = 0; i < 6; ++i) {
			const Point3 bStart{barrelOffsets[i].x, barrelOffsets[i].y, muzzleStartZ};
			const Point3 bEnd{barrelOffsets[i].x, barrelOffsets[i].y, muzzleZ};
			builder.addCylinder(bStart, bEnd, 0.11f, 0.10f, 10, UV_DETAIL, false, false);
			builder.addMuzzleBore(bEnd, Point3{0.0f, 0.0f, 1.0f}, 0.10f, 0.06f, brakeLen * 0.70f, 10, UV_DETAIL, UV_BORE);
		}

		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildShotgun(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.065f;

		buildPivotBallWithDetails(builder, bRad);

		const float recW = bRad * 1.35f;
		const float recH = bRad * 0.90f;
		const float recL = bRad * 0.80f;
		const float recZ = bRad + gap + recL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.04f, recZ}, Point3{recW * 0.5f, recH * 0.5f, recL * 0.5f}, UV_BODY);

		// Heavy circular combat shotgun barrel: 3 sequential sections along Z
		const float breechLen = 0.70f;
		const float midLen = 1.40f;
		const float chokeLen = 0.40f;

		// Section 1: Stepped breech reinforcing sleeve & top fluted rail
		const float breechStartZ = recZ + recL * 0.5f + gap;
		const float breechEndZ = breechStartZ + breechLen;
		builder.addCylinder(Point3{0.0f, 0.04f, breechStartZ}, Point3{0.0f, 0.04f, breechEndZ}, 0.56f, 0.56f, 16, UV_DETAIL, false, false);
		builder.addBox(Point3{0.0f, 0.04f + 0.56f + gap + 0.03f, (breechStartZ + breechEndZ) * 0.5f}, Point3{0.08f, 0.03f, breechLen * 0.40f}, UV_CONDUIT);

		// Section 2: Main smoothbore combat barrel
		const float midStartZ = breechEndZ + gap;
		const float midEndZ = midStartZ + midLen;
		builder.addCylinder(Point3{0.0f, 0.04f, midStartZ}, Point3{0.0f, 0.04f, midEndZ}, 0.48f, 0.46f, 16, UV_BARREL, false, false);

		// Section 3: Heavy tactical combat choke & cavernous central bore
		const float chokeStartZ = midEndZ + gap;
		const float muzzleZ = chokeStartZ + chokeLen;
		builder.addCylinder(Point3{0.0f, 0.04f, chokeStartZ}, Point3{0.0f, 0.04f, muzzleZ}, 0.52f, 0.52f, 16, UV_DETAIL, false, false);
		builder.addMuzzleBore(Point3{0.0f, 0.04f, muzzleZ}, Point3{0.0f, 0.0f, 1.0f}, 0.52f, 0.36f, chokeLen * 0.70f, 16, UV_DETAIL, UV_BORE);

		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildBigBall(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.055f;

		buildPivotBallWithDetails(builder, bRad);

		const float recW = bRad * 1.50f;
		const float recH = bRad * 1.20f;
		const float recL = bRad * 0.95f;
		const float recZ = bRad + gap + recL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.10f, recZ}, Point3{recW * 0.5f, recH * 0.5f, recL * 0.5f}, UV_BODY);

		// 3 Magnetic Ring Accelerators
		const float ringZ[3] = {recZ + recL * 0.5f + gap + 0.35f, recZ + recL * 0.5f + gap + 1.45f, recZ + recL * 0.5f + gap + 2.55f};
		const float ringR[3] = {0.85f, 0.95f, 1.05f};

		for (int i = 0; i < 3; ++i) {
			builder.addCylinder(Point3{0.0f, 0.0f, ringZ[i] - 0.15f}, Point3{0.0f, 0.0f, ringZ[i] + 0.15f}, ringR[i], ringR[i], 16, UV_BODY, false, false);
			const float cRingR = ringR[i] + gap + 0.01f;
			builder.addCylinder(Point3{0.0f, 0.0f, ringZ[i] - 0.08f}, Point3{0.0f, 0.0f, ringZ[i] + 0.08f}, cRingR, cRingR, 16, UV_CONDUIT, false, false);
		}

		// 4 Structural longitudinal guide beams at X,Y = +/- 1.02f
		const float beamStart = recZ + recL * 0.5f + gap;
		const float beamEnd = ringZ[2] + 0.45f;
		const float beamLen = beamEnd - beamStart;
		const float beamMidZ = beamStart + beamLen * 0.5f;
		const float bDist = 1.02f;

		builder.addBox(Point3{-bDist, bDist, beamMidZ}, Point3{0.08f, 0.08f, beamLen * 0.5f}, UV_DETAIL);
		builder.addBox(Point3{bDist, bDist, beamMidZ}, Point3{0.08f, 0.08f, beamLen * 0.5f}, UV_DETAIL);
		builder.addBox(Point3{-bDist, -bDist, beamMidZ}, Point3{0.08f, 0.08f, beamLen * 0.5f}, UV_DETAIL);
		builder.addBox(Point3{bDist, -bDist, beamMidZ}, Point3{0.08f, 0.08f, beamLen * 0.5f}, UV_DETAIL);

		// Magnetic Collimator Muzzle Ring
		const float colStartZ = ringZ[2] + 0.15f + gap;
		const float colEndZ = colStartZ + 0.32f;
		builder.addCylinder(Point3{0.0f, 0.0f, colStartZ}, Point3{0.0f, 0.0f, colEndZ}, 1.06f, 1.06f, 16, UV_BODY, false, false);
		builder.addMuzzleBore(Point3{0.0f, 0.0f, colEndZ}, Point3{0.0f, 0.0f, 1.0f}, 1.06f, 0.72f, 0.22f, 16, UV_DETAIL, UV_BORE);

		const float muzzleZ = colEndZ;
		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildLazerBasic(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.065f;

		buildPivotBallWithDetails(builder, bRad);

		const float recW = bRad * 1.20f;
		const float recH = bRad * 0.92f;
		const float recL = bRad * 0.80f;
		const float recZ = bRad + gap + recL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.05f, recZ}, Point3{recW * 0.5f, recH * 0.5f, recL * 0.5f}, UV_BODY);

		// Flared Waveguide Horn Projector (Sketch Drawing 2)
		const float hornStart = recZ + recL * 0.5f + gap;
		const float hornLen = 2.20f;
		const float hornMidZ = hornStart + hornLen * 0.5f;

		// Open split-aperture waveguide horn: Upper & Lower cowl plates with clear corridor opening
		const float cowlHalfW = 0.58f;
		const float cowlHalfH = 0.08f;
		const float cowlHalfL = hornLen * 0.5f;
		const float upperCowlY = 0.32f;
		const float lowerCowlY = -0.32f;
		builder.addBox(Point3{0.0f, upperCowlY, hornMidZ}, Point3{cowlHalfW, cowlHalfH, cowlHalfL}, UV_BODY);
		builder.addBox(Point3{0.0f, lowerCowlY, hornMidZ}, Point3{cowlHalfW, cowlHalfH, cowlHalfL}, UV_BODY);

		// Top spine neon conduit rail
		const float spineY = upperCowlY + cowlHalfH + gap + 0.03f;
		builder.addBox(Point3{0.0f, spineY, hornMidZ}, Point3{0.14f, 0.03f, hornLen * 0.46f}, UV_CONDUIT);

		// Bottom cooling radiator vent
		const float bellyY = lowerCowlY - cowlHalfH - gap - 0.03f;
		builder.addBox(Point3{0.0f, bellyY, hornMidZ}, Point3{0.20f, 0.03f, hornLen * 0.46f}, UV_DETAIL);

		// Central circular emitter snout and deep aperture bore hole in center corridor
		const float emitterStartZ = hornStart + 0.15f;
		const float emitterEndZ = hornStart + hornLen + 0.15f;
		builder.addCylinder(Point3{0.0f, 0.0f, emitterStartZ}, Point3{0.0f, 0.0f, emitterEndZ}, 0.16f, 0.16f, 12, UV_DETAIL, false, false);
		builder.addMuzzleBore(Point3{0.0f, 0.0f, emitterEndZ}, Point3{0.0f, 0.0f, 1.0f}, 0.16f, 0.09f, 0.35f, 12, UV_DETAIL, UV_BORE);

		const float muzzleZ = emitterEndZ;
		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildLazerMachineGun(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.055f;

		buildPivotBallWithDetails(builder, bRad);

		const float recW = bRad * 1.30f;
		const float recH = bRad * 0.90f;
		const float recL = bRad * 0.85f;
		const float recZ = bRad + gap + recL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.05f, recZ}, Point3{recW * 0.5f, recH * 0.5f, recL * 0.5f}, UV_BODY);

		// Massive lateral cooling radiator banks (Port & Starboard)
		const float radW = 0.16f;
		const float radH = 0.55f;
		const float radL = 1.40f;
		const float radX = recW * 0.5f + gap + radW * 0.5f;
		const float radZ = recZ + 0.25f;
		builder.addBox(Point3{-radX, 0.0f, radZ}, Point3{radW * 0.5f, radH * 0.5f, radL * 0.5f}, UV_DETAIL);
		builder.addBox(Point3{radX, 0.0f, radZ}, Point3{radW * 0.5f, radH * 0.5f, radL * 0.5f}, UV_DETAIL);

		// Static Triple Emitter Battery (Horizontal row: Left, Center, Right)
		const float barrelLen = 3.60f;
		const float barrelStart = recZ + recL * 0.5f + gap;
		const float brakeLen = barrelLen * 0.08f;
		const float barrelEnd = barrelStart + barrelLen - brakeLen - gap;

		const float xOffsets[3] = {-0.46f, 0.0f, 0.46f};
		for (int i = 0; i < 3; ++i) {
			const Point3 start{xOffsets[i], 0.0f, barrelStart};
			const Point3 end{xOffsets[i], 0.0f, barrelEnd};
			builder.addCylinder(start, end, 0.14f, 0.14f, 10, UV_BARREL, false, false);
		}

		// Coolant bridge conduit above barrels (Y = 0.23f)
		const float bridgeZ = barrelStart + barrelLen * 0.40f;
		builder.addBox(Point3{0.0f, 0.23f, bridgeZ}, Point3{0.55f, 0.03f, 0.12f}, UV_CONDUIT);

		// Triple muzzle collimator apertures
		const float muzzleZ = barrelStart + barrelLen;
		for (int i = 0; i < 3; ++i) {
			const Point3 bStart{xOffsets[i], 0.0f, muzzleZ - brakeLen};
			const Point3 bEnd{xOffsets[i], 0.0f, muzzleZ};
			builder.addCylinder(bStart, bEnd, 0.17f, 0.16f, 10, UV_DETAIL, false, false);
			builder.addMuzzleBore(bEnd, Point3{0.0f, 0.0f, 1.0f}, 0.16f, 0.08f, brakeLen * 0.70f, 10, UV_CONDUIT, UV_BORE);
		}

		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildLazerDeletor(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.065f;

		buildPivotBallWithDetails(builder, bRad);

		// Heavy particle beam receiver block
		const float recW = bRad * 1.25f;
		const float recH = bRad * 0.95f;
		const float recL = bRad * 0.85f;
		const float recZ = bRad + gap + recL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.06f, recZ}, Point3{recW * 0.5f, recH * 0.5f, recL * 0.5f}, UV_BODY);

		// Dual swept lateral stabilizer/radiator wings flaring outward from receiver flanks (Sketch Drawing 1)
		const float wingW = 0.22f;
		const float wingH = 0.08f;
		const float wingL = 0.70f;
		const float wingX = recW * 0.5f + gap + wingW * 0.5f;
		builder.addBox(Point3{-wingX, 0.12f, recZ}, Point3{wingW * 0.5f, wingH * 0.5f, wingL * 0.5f}, UV_BODY);
		builder.addBox(Point3{wingX, 0.12f, recZ}, Point3{wingW * 0.5f, wingH * 0.5f, wingL * 0.5f}, UV_BODY);
		builder.addBox(Point3{-wingX, 0.12f + wingH * 0.5f + gap + 0.02f, recZ}, Point3{wingW * 0.35f, 0.02f, wingL * 0.40f}, UV_CONDUIT);
		builder.addBox(Point3{wingX, 0.12f + wingH * 0.5f + gap + 0.02f, recZ}, Point3{wingW * 0.35f, 0.02f, wingL * 0.40f}, UV_CONDUIT);

		// Dual Heavy Split-Aperture Magnetic Guide Prongs (Port & Starboard) - NO BARREL PIPE
		const float prongX = 0.72f;
		const float prongStartZ = recZ + recL * 0.5f + gap;
		const float prongLen = 4.40f;
		const float tipLen = 0.30f;
		const float mainProngLen = prongLen - tipLen - gap;
		const float prongMidZ = prongStartZ + mainProngLen * 0.5f;

		// Base prong housings
		builder.addBox(Point3{-prongX, 0.05f, prongMidZ}, Point3{0.16f, 0.32f, mainProngLen * 0.5f}, UV_BODY);
		builder.addBox(Point3{prongX, 0.05f, prongMidZ}, Point3{0.16f, 0.32f, mainProngLen * 0.5f}, UV_BODY);

		// Central short circular barrel + deep recessed aperture hole between accelerator rails
		const float centerBarrelLen = 2.40f;
		const float centerStart = recZ + recL * 0.5f + gap;
		const float centerEnd = centerStart + centerBarrelLen;
		builder.addCylinder(Point3{0.0f, 0.05f, centerStart}, Point3{0.0f, 0.05f, centerEnd}, 0.30f, 0.30f, 14, UV_BODY, false, false);
		builder.addMuzzleBore(Point3{0.0f, 0.05f, centerEnd}, Point3{0.0f, 0.0f, 1.0f}, 0.30f, 0.18f, 0.45f, 14, UV_DETAIL, UV_BORE);

		// Inner emerald green magnetic acceleration rails (facing the open center corridor)
		const float railInnerX = prongX - 0.16f - gap - 0.04f;
		builder.addBox(Point3{-railInnerX, 0.05f, prongMidZ - 0.20f}, Point3{0.015f, 0.15f, mainProngLen * 0.38f}, UV_CONDUIT);
		builder.addBox(Point3{railInnerX, 0.05f, prongMidZ - 0.20f}, Point3{0.015f, 0.15f, mainProngLen * 0.38f}, UV_CONDUIT);

		// Outer prong heat sink louvers
		const float louvX = prongX + 0.16f + gap + 0.04f;
		builder.addBox(Point3{-louvX, 0.05f, prongMidZ - 0.20f}, Point3{0.015f, 0.18f, mainProngLen * 0.38f}, UV_DETAIL);
		builder.addBox(Point3{louvX, 0.05f, prongMidZ - 0.20f}, Point3{0.015f, 0.18f, mainProngLen * 0.38f}, UV_DETAIL);

		// Forward claw tip caps
		const float tipStartZ = prongStartZ + mainProngLen + gap + 0.04f;
		const float tipEndZ = tipStartZ + tipLen;
		const float tipMidZ = (tipStartZ + tipEndZ) * 0.5f;
		builder.addBox(Point3{-prongX, 0.05f, tipMidZ}, Point3{0.17f, 0.33f, tipLen * 0.5f}, UV_DETAIL);
		builder.addBox(Point3{prongX, 0.05f, tipMidZ}, Point3{0.17f, 0.33f, tipLen * 0.5f}, UV_DETAIL);

		const float muzzleZ = tipEndZ;
		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildLazerShotgun(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.065f;

		buildPivotBallWithDetails(builder, bRad);

		const float recW = bRad * 1.25f;
		const float recH = bRad * 0.90f;
		const float recL = bRad * 0.85f;
		const float recZ = bRad + gap + recL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.04f, recZ}, Point3{recW * 0.5f, recH * 0.5f, recL * 0.5f}, UV_BODY);

		// Top Spine 4-Ring Ribbed Power Capacitor Stack (Sketch Drawing 4)
		const float stackY = bRad * 0.04f + recH * 0.5f + gap + 0.28f;
		const float capZ[4] = {recZ - 0.27f, recZ - 0.09f, recZ + 0.09f, recZ + 0.27f};
		for (int i = 0; i < 4; ++i) {
			builder.addCylinder(Point3{0.0f, stackY, capZ[i] - 0.04f}, Point3{0.0f, stackY, capZ[i] + 0.04f}, 0.22f, 0.22f, 12, UV_DETAIL, true, true);
		}

		// Flared Parabolic Dispersion Dish (Continuous conical shell welded to rim)
		const float dishStart = recZ + recL * 0.5f + gap;
		const float dishLen = 2.20f;
		const float dishEnd = dishStart + dishLen;

		builder.addCylinder(Point3{0.0f, 0.0f, dishStart}, Point3{0.0f, 0.0f, dishEnd}, 0.50f, 1.20f, 16, UV_BODY, false, false);

		// Hollow dish cavity bore & emitter focal lens
		const float muzzleZ = dishEnd;
		builder.addMuzzleBore(Point3{0.0f, 0.0f, muzzleZ}, Point3{0.0f, 0.0f, 1.0f}, 1.20f, 0.82f, 0.25f, 16, UV_CONDUIT, UV_BORE);

		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildMissileBasic(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.055f;

		buildPivotBallWithDetails(builder, bRad);

		// Armored rectangular box pod
		const float podW = 1.45f;
		const float podH = 0.95f;
		const float podL = 2.30f;
		const float podZ = bRad + gap + podL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.05f, podZ}, Point3{podW * 0.5f, podH * 0.5f, podL * 0.5f}, UV_BODY);

		// Twin protruding missile launch cell collars (Left & Right)
		const float frontZ = podZ + podL * 0.5f;
		const float collarStartZ = frontZ + gap;
		const float collarLen = 0.25f;
		const float collarEndZ = collarStartZ + collarLen;
		const float cellX = 0.38f;
		builder.addCylinder(Point3{-cellX, bRad * 0.05f, collarStartZ}, Point3{-cellX, bRad * 0.05f, collarEndZ}, 0.28f, 0.28f, 12, UV_DETAIL, false, false);
		builder.addMuzzleBore(Point3{-cellX, bRad * 0.05f, collarEndZ}, Point3{0.0f, 0.0f, 1.0f}, 0.28f, 0.22f, 0.20f, 12, UV_DETAIL, UV_BORE);

		builder.addCylinder(Point3{cellX, bRad * 0.05f, collarStartZ}, Point3{cellX, bRad * 0.05f, collarEndZ}, 0.28f, 0.28f, 12, UV_DETAIL, false, false);
		builder.addMuzzleBore(Point3{cellX, bRad * 0.05f, collarEndZ}, Point3{0.0f, 0.0f, 1.0f}, 0.28f, 0.22f, 0.20f, 12, UV_DETAIL, UV_BORE);

		// Top targeting sensor mast
		const float mastY = bRad * 0.05f + podH * 0.5f + gap + 0.12f;
		builder.addCylinder(Point3{0.0f, mastY - 0.10f, podZ - 0.20f}, Point3{0.0f, mastY + 0.10f, podZ - 0.20f}, 0.20f, 0.18f, 10, UV_DETAIL, true, true);

		// Orange caution indicator strips along side armor
		const float indX = podW * 0.5f + gap + 0.02f;
		builder.addBox(Point3{-indX, bRad * 0.05f, podZ}, Point3{0.02f, 0.12f, podL * 0.40f}, UV_CONDUIT);
		builder.addBox(Point3{indX, bRad * 0.05f, podZ}, Point3{0.02f, 0.12f, podL * 0.40f}, UV_CONDUIT);

		const float muzzleZ = collarEndZ;
		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildSwarm(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.055f;

		buildPivotBallWithDetails(builder, bRad);

		// Square 2x2 multi-cell pod
		const float podW = 1.35f;
		const float podH = 1.35f;
		const float podL = 2.00f;
		const float podZ = bRad + gap + podL * 0.5f;
		builder.addBox(Point3{0.0f, 0.0f, podZ}, Point3{podW * 0.5f, podH * 0.5f, podL * 0.5f}, UV_BODY);

		// 4 Protruding launch cell collars in a 2x2 grid
		const float frontZ = podZ + podL * 0.5f;
		const float collarStartZ = frontZ + gap;
		const float collarLen = 0.22f;
		const float collarEndZ = collarStartZ + collarLen;
		const float oX[4] = {-0.32f, 0.32f, -0.32f, 0.32f};
		const float oY[4] = {0.32f, 0.32f, -0.32f, -0.32f};
		for (int i = 0; i < 4; ++i) {
			builder.addCylinder(Point3{oX[i], oY[i], collarStartZ}, Point3{oX[i], oY[i], collarEndZ}, 0.22f, 0.22f, 10, UV_DETAIL, false, false);
			builder.addMuzzleBore(Point3{oX[i], oY[i], collarEndZ}, Point3{0.0f, 0.0f, 1.0f}, 0.22f, 0.17f, 0.18f, 10, UV_DETAIL, UV_BORE);
		}

		// Top & bottom orange caution trims
		const float trimY = podH * 0.5f + gap + 0.02f;
		builder.addBox(Point3{0.0f, trimY, podZ}, Point3{podW * 0.40f, 0.02f, podL * 0.40f}, UV_CONDUIT);
		builder.addBox(Point3{0.0f, -trimY, podZ}, Point3{podW * 0.40f, 0.02f, podL * 0.40f}, UV_CONDUIT);

		const float muzzleZ = collarEndZ;
		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildTorpedo(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.065f;

		buildPivotBallWithDetails(builder, bRad);

		// Rear heavy exhaust deflector plate positioned behind exhaust dump nozzles
		const float defZ = -2.16f - gap - 0.14f;
		builder.addBox(Point3{0.0f, bRad * 0.10f, defZ}, Point3{0.55f, 0.32f, 0.08f}, UV_DETAIL);

		// Heavy armored rectangular cassette
		const float podW = 1.55f;
		const float podH = 1.25f;
		const float podL = 2.80f;
		const float podZ = bRad + gap + podL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.05f, podZ}, Point3{podW * 0.5f, podH * 0.5f, podL * 0.5f}, UV_BODY);

		// Armored hazard reinforcement plating on pod flanks and roof with clear gaps
		builder.addBox(Point3{0.0f, bRad * 0.05f + podH * 0.5f + gap + 0.03f, podZ}, Point3{podW * 0.44f, 0.03f, podL * 0.40f}, UV_CONDUIT);
		const float clampX = podW * 0.5f + gap + 0.04f + 0.02f;
		builder.addBox(Point3{-clampX, bRad * 0.05f, podZ}, Point3{0.04f, podH * 0.35f, podL * 0.40f}, UV_DETAIL);
		builder.addBox(Point3{clampX, bRad * 0.05f, podZ}, Point3{0.04f, podH * 0.35f, podL * 0.40f}, UV_DETAIL);

		// Front protruding launcher face with 4x3 (12) Heavy Rocket Tubes (Military MLRS grid)
		const float frontZ = podZ + podL * 0.5f;
		const float collarStartZ = frontZ + gap;
		const float collarLen = 0.22f;
		const float muzzleZ = collarStartZ + collarLen;
		const float cellR = 0.12f;
		const float boreR = 0.085f;
		const float boreDepth = 0.15f; // Strictly contained inside protruding tube
		const float stepX = 0.35f;
		const float stepY = 0.32f;
		for (int row = 0; row < 3; ++row) {
			const float posY = bRad * 0.05f + (static_cast<float>(row) - 1.0f) * stepY;
			for (int col = 0; col < 4; ++col) {
				const float posX = (static_cast<float>(col) - 1.5f) * stepX;
				const Point3 cStart{posX, posY, collarStartZ};
				const Point3 cEnd{posX, posY, muzzleZ};
				builder.addCylinder(cStart, cEnd, cellR, cellR, 10, UV_DETAIL, false, false);
				builder.addMuzzleBore(cEnd, Point3{0.0f, 0.0f, 1.0f}, cellR, boreR, boreDepth, 10, UV_DETAIL, UV_BORE);
			}
		}

		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildNuke(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.065f;

		buildPivotBallWithDetails(builder, bRad);

		// Colossal Atomic Cannon Siege Barrel: 3 Sequential non-overlapping sections
		const float breechLen = 1.35f;
		const float midLen = 1.65f;
		const float brakeLen = 0.60f;

		// Section 1: Heavy breech jacket
		const float breechStartZ = bRad + gap + 0.30f;
		const float breechEndZ = breechStartZ + breechLen;
		builder.addCylinder(Point3{0.0f, 0.05f, breechStartZ}, Point3{0.0f, 0.05f, breechEndZ}, 0.70f, 0.66f, 16, UV_BODY, false, false);
		builder.addBox(Point3{0.0f, 0.05f + 0.70f + gap + 0.03f, (breechStartZ + breechEndZ) * 0.5f}, Point3{0.14f, 0.03f, breechLen * 0.40f}, UV_CONDUIT);

		// Section 2: Stepped cannon barrel core
		const float midStartZ = breechEndZ + gap;
		const float midEndZ = midStartZ + midLen;
		builder.addCylinder(Point3{0.0f, 0.05f, midStartZ}, Point3{0.0f, 0.05f, midEndZ}, 0.58f, 0.54f, 16, UV_BARREL, false, false);

		// Section 3: Reinforced muzzle collar & cavernous bore
		const float brakeStartZ = midEndZ + gap;
		const float muzzleZ = brakeStartZ + brakeLen;
		builder.addCylinder(Point3{0.0f, 0.05f, brakeStartZ}, Point3{0.0f, 0.05f, muzzleZ}, 0.68f, 0.68f, 16, UV_DETAIL, false, false);
		builder.addMuzzleBore(Point3{0.0f, 0.05f, muzzleZ}, Point3{0.0f, 0.0f, 1.0f}, 0.68f, 0.46f, brakeLen * 0.70f, 16, UV_DETAIL, UV_BORE);

		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildMissileSniper(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.065f;

		buildPivotBallWithDetails(builder, bRad);

		// Slender elongated launch silo box
		const float siloW = 0.95f;
		const float siloH = 0.95f;
		const float siloL = 3.60f;
		const float siloZ = bRad + gap + siloL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.04f, siloZ}, Point3{siloW * 0.5f, siloH * 0.5f, siloL * 0.5f}, UV_BODY);

		// Slender protruding missile launch tube collar
		const float frontZ = siloZ + siloL * 0.5f;
		const float collarStartZ = frontZ + gap;
		const float collarLen = 0.30f;
		const float collarEndZ = collarStartZ + collarLen;
		builder.addCylinder(Point3{0.0f, bRad * 0.04f, collarStartZ}, Point3{0.0f, bRad * 0.04f, collarEndZ}, 0.38f, 0.38f, 14, UV_DETAIL, false, false);
		builder.addMuzzleBore(Point3{0.0f, bRad * 0.04f, collarEndZ}, Point3{0.0f, 0.0f, 1.0f}, 0.38f, 0.30f, 0.22f, 14, UV_DETAIL, UV_BORE);

		// High-gain tracking radar dish elevated with clear clearance above silo roof
		const float dishR = 0.32f;
		const float dishY = bRad * 0.04f + siloH * 0.5f + gap + dishR + 0.06f;
		const Point3 dishCenter{0.0f, dishY, siloZ - 0.40f};
		builder.addCylinder(dishCenter - Point3{0, 0, 0.08f}, dishCenter + Point3{0, 0, 0.08f}, dishR, dishR * 0.95f, 14, UV_DETAIL, true, true);

		const float muzzleZ = collarEndZ;
		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	void buildFlares(MeshBuilder& builder, const gen_model::turret::Settings& settings, gen_model::turret::GenerationReport& report) {
		const float bRad = settings.baseRadius;
		const float gap = 0.065f;

		buildPivotBallWithDetails(builder, bRad);

		// Compact armored receiver block
		const float recW = bRad * 1.20f;
		const float recH = bRad * 0.85f;
		const float recL = bRad * 0.70f;
		const float recZ = bRad + gap + recL * 0.5f;
		builder.addBox(Point3{0.0f, bRad * 0.04f, recZ}, Point3{recW * 0.5f, recH * 0.5f, recL * 0.5f}, UV_BODY);

		// Top slider-like release port cassette hatch on receiver roof
		const float roofY = bRad * 0.04f + recH * 0.5f + gap + 0.04f;
		builder.addBox(Point3{0.0f, roofY, recZ}, Point3{recW * 0.40f, 0.04f, recL * 0.38f}, UV_CONDUIT);
		builder.addBox(Point3{0.0f, roofY + 0.04f + gap + 0.02f, recZ}, Point3{recW * 0.28f, 0.02f, recL * 0.26f}, UV_DETAIL);

		// 8-Tube Angled Countermeasure Battery (4 Port, 4 Starboard) canted +/-45 degrees
		const float mLen = 0.70f;
		const float mR = 0.09f;
		const float mBaseZ = recZ + recL * 0.5f + gap + mR * 0.707f + 0.02f;

		// Port bank (4 tubes canted -45 degrees)
		const Point3 pDir = normalize(Point3{-0.707f, 0.0f, 0.707f});
		const float offsetsY[2] = {bRad * 0.04f + 0.18f, bRad * 0.04f - 0.18f};
		const float offsetsX[2] = {-0.20f, -0.56f};
		for (int r = 0; r < 2; ++r) {
			for (int c = 0; c < 2; ++c) {
				const Point3 pBase{offsetsX[c], offsetsY[r], mBaseZ};
				const Point3 pTop = pBase + pDir * mLen;
				builder.addCylinder(pBase, pTop, mR, mR, 10, UV_DETAIL, true, false);
				builder.addMuzzleBore(pTop, pDir, mR, mR * 0.65f, mLen * 0.40f, 10, UV_DETAIL, UV_BORE);
			}
		}

		// Starboard bank (4 tubes canted +45 degrees)
		const Point3 sDir = normalize(Point3{0.707f, 0.0f, 0.707f});
		for (int r = 0; r < 2; ++r) {
			for (int c = 0; c < 2; ++c) {
				const Point3 sBase{-offsetsX[c], offsetsY[r], mBaseZ};
				const Point3 sTop = sBase + sDir * mLen;
				builder.addCylinder(sBase, sTop, mR, mR, 10, UV_DETAIL, true, false);
				builder.addMuzzleBore(sTop, sDir, mR, mR * 0.65f, mLen * 0.40f, 10, UV_DETAIL, UV_BORE);
			}
		}

		const float muzzleZ = mBaseZ + mLen * 0.707f;
		report.pivotPosition = Point3{0.0f, 0.0f, 0.0f};
		report.muzzlePosition = Point3{0.0f, 0.0f, muzzleZ};
	}

	TextureData generateAlbedoTexture(int width, int height, gen_model::turret::Archetype archetype) {
		TextureData tex;
		tex.width = width;
		tex.height = height;
		tex.rgba.resize(width * height * 4);

		// Energy neon color selection based on weapon class
		const bool isLaser = (archetype == gen_model::turret::Archetype::LazerDeletor ||
		                      archetype == gen_model::turret::Archetype::LazerShotgun ||
		                      archetype == gen_model::turret::Archetype::LazerBasic ||
		                      archetype == gen_model::turret::Archetype::LazerMachineGun);
		const bool isMissile = (archetype == gen_model::turret::Archetype::MissileBasic ||
		                        archetype == gen_model::turret::Archetype::Swarm ||
		                        archetype == gen_model::turret::Archetype::Torpedo ||
		                        archetype == gen_model::turret::Archetype::Nuke ||
		                        archetype == gen_model::turret::Archetype::MissileSniper ||
		                        archetype == gen_model::turret::Archetype::Flares);

		// Core neon color: Vivid Emerald Green for lasers (#00ff66), Warm Orange for missiles (#ffa100), Electric Cyan for kinetic (#00f0ff)
		std::uint8_t neonCoreR = 0, neonCoreG = 240, neonCoreB = 255;
		std::uint8_t neonGlowR = 56, neonGlowG = 189, neonGlowB = 248;
		if (isLaser) {
			neonCoreR = 0;   neonCoreG = 255; neonCoreB = 102;
			neonGlowR = 74;  neonGlowG = 222; neonGlowB = 128;
		} else if (isMissile) {
			neonCoreR = 255; neonCoreG = 161; neonCoreB = 0;
			neonGlowR = 251; neonGlowG = 191; neonGlowB = 36;
		}

		for (int y = 0; y < height; ++y) {
			for (int x = 0; x < width; ++x) {
				const int index = (y * width + x) * 4;
				const float u = static_cast<float>(x) / static_cast<float>(width);
				const float v = static_cast<float>(y) / static_cast<float>(height);

				// Base default: Pearl white ceramic armor (#e6edf3)
				std::uint8_t r = 230;
				std::uint8_t g = 237;
				std::uint8_t b = 243;

				if (u < 0.5f && v < 0.5f) {
					// UV_BASE: Light slate pivot sphere (#cbd5e1 with fine circumferential panel lines)
					r = 203;
					g = 213;
					b = 225;
					if ((x % 32 == 0) || (y % 32 == 0)) {
						// Subtle darker armor panel seam
						r = 148;
						g = 163;
						b = 184;
					}
				} else if (u >= 0.5f && v < 0.5f) {
					// UV_BODY: Crisp white ceramic mantle/receiver (#f1f5f9) with chamfer edge shading
					r = 241;
					g = 245;
					b = 249;
					if (u > 0.90f || v > 0.42f) {
						r = 210;
						g = 220;
						b = 230;
					}
				} else if (u < 0.5f && v >= 0.5f) {
					// Lower-left quadrant: contains UV_BARREL, UV_BORE, and UV_CONDUIT
					if (u >= UV_CONDUIT.u0 && u <= UV_CONDUIT.u1 && v >= UV_CONDUIT.v0 && v <= UV_CONDUIT.v1) {
						// Illuminated energy conduit line: intense neon center with soft outer falloff
						const float cv = (v - UV_CONDUIT.v0) / (UV_CONDUIT.v1 - UV_CONDUIT.v0);
						const float distToCenter = std::abs(cv - 0.5f) * 2.0f;
						if (distToCenter < 0.35f) {
							// High-intensity core
							r = neonCoreR;
							g = neonCoreG;
							b = neonCoreB;
						} else {
							// Soft illuminated halo
							const float t = (distToCenter - 0.35f) / 0.65f;
							r = static_cast<std::uint8_t>((1.0f - t) * neonGlowR + t * 24);
							g = static_cast<std::uint8_t>((1.0f - t) * neonGlowG + t * 32);
							b = static_cast<std::uint8_t>((1.0f - t) * neonGlowB + t * 45);
						}
					} else if (u < 0.22f && v > 0.80f) {
						// Deep bore shadow void: pitch black (#080a0e)
						r = 8;
						g = 10;
						b = 14;
					} else {
						// Barrel pipe steel: deep graphite slate (#334155)
						r = 51;
						g = 65;
						b = 85;
						if (y % 16 < 3) {
							// Longitudinal barrel flute groove
							r = 30;
							g = 41;
							b = 59;
						}
					}
				} else {
					// UV_DETAIL (u >= 0.5f && v >= 0.5f): Dark mechanical chassis (#1e293b)
					r = 30;
					g = 41;
					b = 59;

					// Heat sink vent slats & optical details
					if (u > 0.82f && v > 0.82f) {
						// Optical sensor / emitter focal point: glowing neon
						r = neonCoreR;
						g = neonCoreG;
						b = neonCoreB;
					} else if ((x % 16 < 4) && v < 0.80f) {
						// Heat radiator grill slots
						r = 15;
						g = 23;
						b = 42;
					}
				}

				tex.rgba[index] = r;
				tex.rgba[index + 1] = g;
				tex.rgba[index + 2] = b;
				tex.rgba[index + 3] = 255;
			}
		}
		return tex;
	}

	TextureData generateNormalMap(int width, int height) {
		TextureData norm;
		norm.width = width;
		norm.height = height;
		norm.rgba.resize(width * height * 4);

		for (int y = 0; y < height; ++y) {
			for (int x = 0; x < width; ++x) {
				const int index = (y * width + x) * 4;
				const float u = static_cast<float>(x) / static_cast<float>(width);
				const float v = static_cast<float>(y) / static_cast<float>(height);

				// Neutral normal in tangent space: (128, 128, 255)
				std::uint8_t nx = 128;
				std::uint8_t ny = 128;
				std::uint8_t nz = 255;

				if (u >= UV_CONDUIT.u0 && u <= UV_CONDUIT.u1 && v >= UV_CONDUIT.v0 && v <= UV_CONDUIT.v1) {
					// Recessed conduit channel edges
					const float cv = (v - UV_CONDUIT.v0) / (UV_CONDUIT.v1 - UV_CONDUIT.v0);
					if (cv < 0.15f) {
						ny = 90; // Slanted wall facing +Y
					} else if (cv > 0.85f) {
						ny = 166; // Slanted wall facing -Y
					}
				} else if ((x % 64 == 0 || y % 64 == 0) && !(u < 0.22f && v > 0.80f)) {
					// Panel seam relief
					nx = 110;
					ny = 110;
					nz = 240;
				}

				norm.rgba[index] = nx;
				norm.rgba[index + 1] = ny;
				norm.rgba[index + 2] = nz;
				norm.rgba[index + 3] = 255;
			}
		}
		return norm;
	}
}

namespace gen_model::turret {

Settings defaultBasicShooter() {
	Settings s;
	s.id = "basic_shooter";
	s.archetype = Archetype::BasicShooter;
	s.seed = 1001u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 5.20f;
	s.barrelRadius = 0.42f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultHeavyMgRifle() {
	Settings s;
	s.id = "heavy_mg_rifle";
	s.archetype = Archetype::HeavyMgRifle;
	s.seed = 2002u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 6.80f;
	s.barrelRadius = 0.46f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultLazerDeletor() {
	Settings s;
	s.id = "lazer_deletor";
	s.archetype = Archetype::LazerDeletor;
	s.seed = 3003u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 7.00f;
	s.barrelRadius = 0.45f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultLazerShotgun() {
	Settings s;
	s.id = "lazer_shotgun";
	s.archetype = Archetype::LazerShotgun;
	s.seed = 4004u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 4.50f;
	s.barrelRadius = 0.48f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultSniper() {
	Settings s;
	s.id = "sniper";
	s.archetype = Archetype::Sniper;
	s.seed = 5005u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 6.80f;
	s.barrelRadius = 0.42f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultBurstSniper() {
	Settings s;
	s.id = "burstSniper";
	s.archetype = Archetype::BurstSniper;
	s.seed = 6006u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 5.80f;
	s.barrelRadius = 0.44f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultMachineGun() {
	Settings s;
	s.id = "machineGun";
	s.archetype = Archetype::MachineGun;
	s.seed = 7007u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 5.20f;
	s.barrelRadius = 0.45f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultShotgun() {
	Settings s;
	s.id = "shotgun";
	s.archetype = Archetype::Shotgun;
	s.seed = 8008u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 4.00f;
	s.barrelRadius = 0.50f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultBigBall() {
	Settings s;
	s.id = "bigBall";
	s.archetype = Archetype::BigBall;
	s.seed = 9009u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 5.00f;
	s.barrelRadius = 0.60f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultLazerBasic() {
	Settings s;
	s.id = "lazerBasic";
	s.archetype = Archetype::LazerBasic;
	s.seed = 1010u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 4.00f;
	s.barrelRadius = 0.44f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultLazerMachineGun() {
	Settings s;
	s.id = "lazerMachineGun";
	s.archetype = Archetype::LazerMachineGun;
	s.seed = 1111u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 4.80f;
	s.barrelRadius = 0.46f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultMissileBasic() {
	Settings s;
	s.id = "missileBasic";
	s.archetype = Archetype::MissileBasic;
	s.seed = 1212u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 3.80f;
	s.barrelRadius = 0.50f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultSwarm() {
	Settings s;
	s.id = "swarm";
	s.archetype = Archetype::Swarm;
	s.seed = 1313u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 3.60f;
	s.barrelRadius = 0.48f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultTorpedo() {
	Settings s;
	s.id = "torpedo";
	s.archetype = Archetype::Torpedo;
	s.seed = 1414u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 4.80f;
	s.barrelRadius = 0.55f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultNuke() {
	Settings s;
	s.id = "nuke";
	s.archetype = Archetype::Nuke;
	s.seed = 1515u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 4.70f;
	s.barrelRadius = 0.58f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultMissileSniper() {
	Settings s;
	s.id = "missileSniper";
	s.archetype = Archetype::MissileSniper;
	s.seed = 1616u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 5.20f;
	s.barrelRadius = 0.45f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

Settings defaultFlares() {
	Settings s;
	s.id = "flares";
	s.archetype = Archetype::Flares;
	s.seed = 1717u;
	s.baseRadius = 1.0f;
	s.baseHeight = 0.10f;
	s.barrelLength = 3.20f;
	s.barrelRadius = 0.40f;
	s.textureWidth = 512;
	s.textureHeight = 512;
	return s;
}

GeneratedTurret generate(const Settings& settings) {
	if (settings.baseRadius <= 0.0f || settings.baseHeight <= 0.0f)
		throw std::invalid_argument("Turret base dimensions must be positive");
	if (settings.barrelLength <= 0.0f || settings.barrelRadius <= 0.0f)
		throw std::invalid_argument("Turret barrel dimensions must be positive");

	MeshBuilder builder;
	GenerationReport report;
	report.id = settings.id;
	report.archetype = settings.archetype;

	if (settings.archetype == Archetype::BasicShooter) {
		buildBasicShooter(builder, settings, report);
	} else if (settings.archetype == Archetype::HeavyMgRifle) {
		buildHeavyMgRifle(builder, settings, report);
	} else if (settings.archetype == Archetype::Sniper) {
		buildSniper(builder, settings, report);
	} else if (settings.archetype == Archetype::BurstSniper) {
		buildBurstSniper(builder, settings, report);
	} else if (settings.archetype == Archetype::MachineGun) {
		buildMachineGun(builder, settings, report);
	} else if (settings.archetype == Archetype::Shotgun) {
		buildShotgun(builder, settings, report);
	} else if (settings.archetype == Archetype::BigBall) {
		buildBigBall(builder, settings, report);
	} else if (settings.archetype == Archetype::LazerBasic) {
		buildLazerBasic(builder, settings, report);
	} else if (settings.archetype == Archetype::LazerMachineGun) {
		buildLazerMachineGun(builder, settings, report);
	} else if (settings.archetype == Archetype::LazerDeletor) {
		buildLazerDeletor(builder, settings, report);
	} else if (settings.archetype == Archetype::LazerShotgun) {
		buildLazerShotgun(builder, settings, report);
	} else if (settings.archetype == Archetype::MissileBasic) {
		buildMissileBasic(builder, settings, report);
	} else if (settings.archetype == Archetype::Swarm) {
		buildSwarm(builder, settings, report);
	} else if (settings.archetype == Archetype::Torpedo) {
		buildTorpedo(builder, settings, report);
	} else if (settings.archetype == Archetype::Nuke) {
		buildNuke(builder, settings, report);
	} else if (settings.archetype == Archetype::MissileSniper) {
		buildMissileSniper(builder, settings, report);
	} else if (settings.archetype == Archetype::Flares) {
		buildFlares(builder, settings, report);
	}

	float maxRadiusSq = 0.0f;
	float maxHeight = 0.0f;
	for (const auto& p : builder.mesh.positions) {
		const float radSq = p.x * p.x + p.z * p.z;
		if (radSq > maxRadiusSq)
			maxRadiusSq = radSq;
		if (p.y > maxHeight)
			maxHeight = p.y;
	}
	report.boundingRadius = std::sqrt(maxRadiusSq);
	report.boundingHeight = maxHeight;
	report.vertexCount = builder.mesh.positions.size();
	report.triangleCount = builder.mesh.triangles.size();

	GeneratedTurret result;
	result.asset.mesh = std::move(builder.mesh);
	result.asset.texture = generateAlbedoTexture(settings.textureWidth, settings.textureHeight, settings.archetype);
	result.asset.normalMap = generateNormalMap(settings.textureWidth, settings.textureHeight);
	result.report = report;
	return result;
}

} // namespace gen_model::turret

