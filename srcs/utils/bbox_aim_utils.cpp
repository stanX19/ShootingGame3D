#include "utils/bbox_aim_utils.hpp"
#include "utils/vector_rotation_utils.hpp"
#include "raymath.h"
#include <cmath>
#include <algorithm>

namespace {

struct EdgeDef {
	int v0;
	int v1;
	int face0;
	int face1;
};

bool isPointInsideBox(Vector3 point, const BoundingBox &box) {
	return (point.x >= box.min.x && point.x <= box.max.x &&
	        point.y >= box.min.y && point.y <= box.max.y &&
	        point.z >= box.min.z && point.z <= box.max.z);
}

void computeBoxCorners(const BoundingBox &box, Vector3 *outCorners) {
	outCorners[0] = Vector3{box.min.x, box.min.y, box.min.z};
	outCorners[1] = Vector3{box.min.x, box.min.y, box.max.z};
	outCorners[2] = Vector3{box.min.x, box.max.y, box.min.z};
	outCorners[3] = Vector3{box.min.x, box.max.y, box.max.z};
	outCorners[4] = Vector3{box.max.x, box.min.y, box.min.z};
	outCorners[5] = Vector3{box.max.x, box.min.y, box.max.z};
	outCorners[6] = Vector3{box.max.x, box.max.y, box.min.z};
	outCorners[7] = Vector3{box.max.x, box.max.y, box.max.z};
}

void computeFaceVisibility(Vector3 point, const BoundingBox &box, bool *outVis) {
	outVis[0] = (point.x < box.min.x); // -X
	outVis[1] = (point.x > box.max.x); // +X
	outVis[2] = (point.y < box.min.y); // -Y
	outVis[3] = (point.y > box.max.y); // +Y
	outVis[4] = (point.z < box.min.z); // -Z
	outVis[5] = (point.z > box.max.z); // +Z
}

struct SilhouettePlane {
	Vector3 start;
	Vector3 end;
	Vector3 inwardNormal;
};

int collectSilhouettePlanes(
	Vector3 shipPosition,
	const BoundingBox &box,
	SilhouettePlane *outPlanes
) {
	Vector3 corners[8];
	computeBoxCorners(box, corners);

	bool faceVis[6];
	computeFaceVisibility(shipPosition, box, faceVis);

	const Vector3 boxCenter = Vector3Scale(Vector3Add(box.min, box.max), 0.5f);
	const Vector3 toCenter = Vector3Subtract(boxCenter, shipPosition);

	const EdgeDef edgeDefs[12] = {
		{0, 1, 0, 2}, {2, 3, 0, 3}, {4, 5, 1, 2}, {6, 7, 1, 3},
		{0, 2, 0, 4}, {1, 3, 0, 5}, {4, 6, 1, 4}, {5, 7, 1, 5},
		{0, 4, 2, 4}, {1, 5, 2, 5}, {2, 6, 3, 4}, {3, 7, 3, 5}
	};

	int count = 0;
	for (int i = 0; i < 12; ++i) {
		const EdgeDef &def = edgeDefs[i];
		if (faceVis[def.face0] == faceVis[def.face1]) {
			continue;
		}
		const Vector3 A = corners[def.v0];
		const Vector3 B = corners[def.v1];
		const Vector3 edgeDir = Vector3Subtract(B, A);
		const Vector3 toA = Vector3Subtract(A, shipPosition);
		Vector3 normal = Vector3Normalize(Vector3CrossProduct(edgeDir, toA));

		if (Vector3DotProduct(normal, toCenter) < 0.0f) {
			normal = Vector3Scale(normal, -1.0f);
		}

		outPlanes[count].start = A;
		outPlanes[count].end = B;
		outPlanes[count].inwardNormal = normal;
		count++;
	}
	return count;
}

static bool projectConeAimPass(Vector3 &clamped, const SilhouettePlane *planes, int planeCount) {
	bool anyViolated = false;
	for (int i = 0; i < planeCount; ++i) {
		const float dot = Vector3DotProduct(clamped, planes[i].inwardNormal);
		if (dot >= 0.0f) {
			continue;
		}
		clamped = Vector3Normalize(Vector3Subtract(clamped, Vector3Scale(planes[i].inwardNormal, dot - 0.001f)));
		anyViolated = true;
	}
	return anyViolated;
}

Vector3 projectConeAim(Vector3 normFwd, const SilhouettePlane *planes, int planeCount) {
	Vector3 clamped = normFwd;
	for (int iter = 0; iter < 4; ++iter) {
		if (!projectConeAimPass(clamped, planes, planeCount)) {
			break;
		}
	}
	return clamped;
}

static int findMostViolatedSilhouettePlane(Vector3 normFwd, const SilhouettePlane *planes, int planeCount) {
	int mostViolatedIdx = -1;
	float minDot = 0.0f;
	for (int i = 0; i < planeCount; ++i) {
		const float dot = Vector3DotProduct(normFwd, planes[i].inwardNormal);
		if (dot < minDot) {
			minDot = dot;
			mostViolatedIdx = i;
		}
	}
	return mostViolatedIdx;
}

} // namespace

utils::geometry::BBoxAimIntersection utils::geometry::calculateBBoxAimIntersection(
	const Vector3 &shipPosition,
	const Vector3 &shipForward,
	const ::geometry::BBox &destinationBounds
) {
	return utils::geometry::calculateBBoxAimIntersection(shipPosition, shipForward, destinationBounds.toRaylib());
}

utils::geometry::BBoxAimIntersection utils::geometry::calculateBBoxAimIntersection(
	const Vector3 &shipPosition,
	const Vector3 &shipForward,
	const BoundingBox &destinationBounds
) {
	if (isPointInsideBox(shipPosition, destinationBounds)) {
		return utils::geometry::BBoxAimIntersection{
			true, 0.0f, shipForward, destinationBounds.min, destinationBounds.max
		};
	}

	const Vector3 normFwd = Vector3Normalize(shipForward);
	const Ray ray{shipPosition, normFwd};
	const RayCollision directCol = GetRayCollisionBox(ray, destinationBounds);
	if (directCol.hit) {
		return utils::geometry::BBoxAimIntersection{
			true, 0.0f, normFwd, directCol.point, directCol.point
		};
	}

	SilhouettePlane planes[12];
	const int planeCount = collectSilhouettePlanes(shipPosition, destinationBounds, planes);
	const Vector3 boxCenter = Vector3Scale(Vector3Add(destinationBounds.min, destinationBounds.max), 0.5f);
	const Vector3 toCenter = Vector3Subtract(boxCenter, shipPosition);

	if (planeCount == 0 || Vector3DotProduct(normFwd, toCenter) <= 0.0f) {
		const Vector3 fallbackDir = Vector3Normalize(toCenter);
		return utils::geometry::BBoxAimIntersection{
			false, angleDifference(normFwd, fallbackDir), fallbackDir, destinationBounds.min, destinationBounds.max
		};
	}

	const int mostViolatedIdx = findMostViolatedSilhouettePlane(normFwd, planes, planeCount);
	if (mostViolatedIdx == -1) {
		return utils::geometry::BBoxAimIntersection{
			true, 0.0f, normFwd, destinationBounds.min, destinationBounds.max
		};
	}

	const Vector3 clamped = projectConeAim(normFwd, planes, planeCount);
	const float angleDeg = angleDifference(normFwd, clamped);
	return utils::geometry::BBoxAimIntersection{
		false, angleDeg, clamped, planes[mostViolatedIdx].start, planes[mostViolatedIdx].end
	};
}
