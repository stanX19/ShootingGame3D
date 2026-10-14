#include "collision_algorithm.hpp"
#include "debug/collision_debug.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace
{
	constexpr float epsilon = 0.000001f;
	constexpr float twoPi = 6.283185307179586f;

	struct SweepContext
	{
		const CollisionModel &mesh;
		Matrix baseTransform;
		Vector3 meshStart;
		Vector3 meshDisplacement;
		Vector3 sphereStart;
		Vector3 sphereDisplacement;
		float sphereRadius;
		float startDt;
		float endDt;
		std::optional<CollisionHit> earliestHit;
	};


	float getAxisValue(const Vector3 &value, int axis)
	{
		if (axis == 0)
			return value.x;
		if (axis == 1)
			return value.y;
		return value.z;
	}

	BoundingBox expandBounds(const BoundingBox &bounds, float amount)
	{
		const Vector3 expansion{amount, amount, amount};
		return BoundingBox{
			bounds.min - expansion,
			bounds.max + expansion
		};
	}

	BoundingBox transformBounds(const BoundingBox &bounds, const Matrix &transform)
	{
		const Vector3 center = (bounds.min + bounds.max) * 0.5f;
		const Vector3 extents = (bounds.max - bounds.min) * 0.5f;
		const Vector3 newCenter = Vector3Transform(center, transform);
		const Vector3 newExtents{
			std::fabs(transform.m0) * extents.x + std::fabs(transform.m4) * extents.y + std::fabs(transform.m8) * extents.z,
			std::fabs(transform.m1) * extents.x + std::fabs(transform.m5) * extents.y + std::fabs(transform.m9) * extents.z,
			std::fabs(transform.m2) * extents.x + std::fabs(transform.m6) * extents.y + std::fabs(transform.m10) * extents.z
		};
		return BoundingBox{
			newCenter - newExtents,
			newCenter + newExtents
		};
	}

	bool sweptPointIntersectsBounds(
		const Vector3 &start,
		const Vector3 &displacement,
		const BoundingBox &bounds,
		float startDt,
		float endDt
	)
	{
		float intervalStart = startDt;
		float intervalEnd = endDt;

		for (int axis = 0; axis < 3; ++axis)
		{
			const float startValue = getAxisValue(start, axis);
			const float displacementValue = getAxisValue(displacement, axis);
			const float minValue = getAxisValue(bounds.min, axis);
			const float maxValue = getAxisValue(bounds.max, axis);

			if (std::fabs(displacementValue) < epsilon)
			{
				if (startValue < minValue || startValue > maxValue)
					return false;
				continue;
			}

			float axisStart = (minValue - startValue) / displacementValue;
			float axisEnd = (maxValue - startValue) / displacementValue;
			if (axisStart > axisEnd)
				std::swap(axisStart, axisEnd);

			intervalStart = std::max(intervalStart, axisStart);
			intervalEnd = std::min(intervalEnd, axisEnd);
			if (intervalStart > intervalEnd)
				return false;
		}

		return true;
	}

	Matrix getBaseTransform(
		const CollisionModel &mesh,
		const CollisionMeshInstance &instance
	)
	{
		const Matrix scale = MatrixScale(
			instance.scale.x,
			instance.scale.y,
			instance.scale.z
		);
		const Matrix rotation = QuaternionToMatrix(instance.rotation);
		return MatrixMultiply(
			mesh.staticTransform,
			MatrixMultiply(scale, rotation)
		);
	}

	CollisionTriangle transformTriangle(
		const CollisionTriangle &triangle,
		const Matrix &transform
	)
	{
		return CollisionTriangle{
			Vector3Transform(triangle.a, transform),
			Vector3Transform(triangle.b, transform),
			Vector3Transform(triangle.c, transform)
		};
	}

	Vector3 getMeshStart(const CollisionMeshInstance &instance)
	{
		return instance.previousPosition +
			Vector3RotateByQuaternion(instance.translation, instance.rotation);
	}

	Vector3 closestPointOnSegment(
		const Vector3 &point,
		const Vector3 &start,
		const Vector3 &end
	)
	{
		const Vector3 edge = end - start;
		const float edgeLengthSquared = Vector3LengthSqr(edge);
		if (edgeLengthSquared < epsilon)
			return start;

		const float ratio = std::clamp(
			Vector3DotProduct(point - start, edge) / edgeLengthSquared,
			0.0f,
			1.0f
		);
		return start + edge * ratio;
	}

	Vector3 closestPointOnTriangle(
		const Vector3 &point,
		const CollisionTriangle &triangle
	)
	{
		const Vector3 ab = triangle.b - triangle.a;
		const Vector3 ac = triangle.c - triangle.a;
		const Vector3 ap = point - triangle.a;
		const float d1 = Vector3DotProduct(ab, ap);
		const float d2 = Vector3DotProduct(ac, ap);
		if (d1 <= 0.0f && d2 <= 0.0f)
			return triangle.a;

		const Vector3 bp = point - triangle.b;
		const float d3 = Vector3DotProduct(ab, bp);
		const float d4 = Vector3DotProduct(ac, bp);
		if (d3 >= 0.0f && d4 <= d3)
			return triangle.b;

		const float vc = d1 * d4 - d3 * d2;
		if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f)
		{
			const float ratio = d1 / (d1 - d3);
			return triangle.a + ab * ratio;
		}

		const Vector3 cp = point - triangle.c;
		const float d5 = Vector3DotProduct(ab, cp);
		const float d6 = Vector3DotProduct(ac, cp);
		if (d6 >= 0.0f && d5 <= d6)
			return triangle.c;

		const float vb = d5 * d2 - d1 * d6;
		if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f)
		{
			const float ratio = d2 / (d2 - d6);
			return triangle.a + ac * ratio;
		}

		const float va = d3 * d6 - d5 * d4;
		if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f)
		{
			const Vector3 edge = triangle.c - triangle.b;
			const float ratio = (d4 - d3) / ((d4 - d3) + (d5 - d6));
			return triangle.b + edge * ratio;
		}

		const float denominator = 1.0f / (va + vb + vc);
		const float barycentricB = vb * denominator;
		const float barycentricC = vc * denominator;
		return triangle.a + ab * barycentricB + ac * barycentricC;
	}

	float getTriangleSolidAngle(
		const Vector3 &point,
		const CollisionTriangle &triangle
	)
	{
		const Vector3 a = triangle.a - point;
		const Vector3 b = triangle.b - point;
		const Vector3 c = triangle.c - point;
		const float lengthA = Vector3Length(a);
		const float lengthB = Vector3Length(b);
		const float lengthC = Vector3Length(c);
		if (lengthA < epsilon || lengthB < epsilon || lengthC < epsilon)
			return 0.0f;

		const float numerator = Vector3DotProduct(
			a,
			Vector3CrossProduct(b, c)
		);
		const float denominator =
			lengthA * lengthB * lengthC
			+ Vector3DotProduct(a, b) * lengthC
			+ Vector3DotProduct(b, c) * lengthA
			+ Vector3DotProduct(c, a) * lengthB;

		return 2.0f * std::atan2(numerator, denominator);
	}

	bool isPointInsideMesh(const SweepContext &context)
	{
		COLLISION_DIAG_INC(pointInsideMeshCalls);
		const Matrix invTransform = MatrixInvert(context.baseTransform);
		const Vector3 localPoint = Vector3Transform(context.sphereStart, invTransform);

		if (localPoint.x < context.mesh.bounds.min.x || localPoint.x > context.mesh.bounds.max.x ||
			localPoint.y < context.mesh.bounds.min.y || localPoint.y > context.mesh.bounds.max.y ||
			localPoint.z < context.mesh.bounds.min.z || localPoint.z > context.mesh.bounds.max.z)
		{
			COLLISION_DIAG_INC(pointInsideMeshAabbRejects);
			return false;
		}

		COLLISION_DIAG_INC(pointInsideMeshLoops);
		COLLISION_DIAG_TIME_START(tStart);
		float solidAngle = 0.0f;
		for (const CollisionTriangle &localTriangle : context.mesh.triangles)
		{
			solidAngle += getTriangleSolidAngle(localPoint, localTriangle);
		}
		COLLISION_DIAG_ADD(pointInsideMeshTrianglesEvaluated, context.mesh.triangles.size());
		COLLISION_DIAG_TIME_RECORD(pointInsideMeshTotalNanos, tStart);

		return std::fabs(solidAngle) > twoPi;
	}

	bool pointInsideTriangle(
		const Vector3 &point,
		const CollisionTriangle &triangle,
		const Vector3 &normal
	)
	{
		const Vector3 edgeAB = triangle.b - triangle.a;
		const Vector3 edgeBC = triangle.c - triangle.b;
		const Vector3 edgeCA = triangle.a - triangle.c;
		const Vector3 pointA = point - triangle.a;
		const Vector3 pointB = point - triangle.b;
		const Vector3 pointC = point - triangle.c;

		return Vector3DotProduct(Vector3CrossProduct(edgeAB, pointA), normal) >= -epsilon &&
			Vector3DotProduct(Vector3CrossProduct(edgeBC, pointB), normal) >= -epsilon &&
			Vector3DotProduct(Vector3CrossProduct(edgeCA, pointC), normal) >= -epsilon;
	}

	std::optional<float> getEarliestQuadraticRoot(
		float a,
		float b,
		float c,
		float startDt,
		float endDt
	)
	{
		if (std::fabs(a) < epsilon)
		{
			if (std::fabs(b) < epsilon)
				return std::nullopt;
			const float root = -c / b;
			if (root >= startDt - epsilon && root <= endDt + epsilon)
				return std::clamp(root, startDt, endDt);
			return std::nullopt;
		}

		const float discriminant = b * b - 4.0f * a * c;
		if (discriminant < 0.0f)
			return std::nullopt;

		const float sqrtDiscriminant = std::sqrt(discriminant);
		const float denominator = 2.0f * a;
		const float roots[2]{
			(-b - sqrtDiscriminant) / denominator,
			(-b + sqrtDiscriminant) / denominator
		};
		float earliestRoot = std::numeric_limits<float>::infinity();
		for (float root : roots)
		{
			if (root >= startDt - epsilon && root <= endDt + epsilon)
				earliestRoot = std::min(earliestRoot, root);
		}

		if (!std::isfinite(earliestRoot))
			return std::nullopt;
		return std::clamp(earliestRoot, startDt, endDt);
	}

	Vector3 getSafeNormal(const Vector3 &value, const Vector3 &fallback)
	{
		if (Vector3LengthSqr(value) < epsilon)
			return fallback;
		return Vector3Normalize(value);
	}

	void considerHit(
		SweepContext &context,
		float collisionDt,
		const Vector3 &surfacePoint,
		const Vector3 &normal
	)
	{
		if (collisionDt < context.startDt - epsilon || collisionDt > context.endDt + epsilon)
			return;
		if (context.earliestHit && collisionDt >= context.earliestHit->collisionDt - epsilon)
			return;

		context.earliestHit = CollisionHit{
			std::clamp(collisionDt, context.startDt, context.endDt),
			surfacePoint + context.meshStart + context.meshDisplacement * collisionDt,
			getSafeNormal(normal, Vector3{0.0f, 1.0f, 0.0f})
		};
	}

	void testMovingPointAgainstSphere(
		SweepContext &context,
		const Vector3 &center,
		const Vector3 &fallbackNormal
	)
	{
		const Vector3 offset = context.sphereStart - center;
		const float radiusSquared = context.sphereRadius * context.sphereRadius;
		const float a = Vector3LengthSqr(context.sphereDisplacement);
		const float b = 2.0f * Vector3DotProduct(offset, context.sphereDisplacement);
		const float c = Vector3LengthSqr(offset) - radiusSquared;
		const std::optional<float> root = getEarliestQuadraticRoot(
			a,
			b,
			c,
			context.startDt,
			context.endDt
		);
		if (!root)
			return;

		const Vector3 sphereCenter = context.sphereStart + context.sphereDisplacement * *root;
		considerHit(
			context,
			*root,
			center,
			getSafeNormal(sphereCenter - center, fallbackNormal)
		);
	}

	void testMovingPointAgainstEdge(
		SweepContext &context,
		const Vector3 &edgeStart,
		const Vector3 &edgeEnd,
		const Vector3 &fallbackNormal
	)
	{
		const Vector3 edge = edgeEnd - edgeStart;
		const float edgeLengthSquared = Vector3LengthSqr(edge);
		if (edgeLengthSquared < epsilon)
		{
			testMovingPointAgainstSphere(context, edgeStart, fallbackNormal);
			return;
		}

		const Vector3 pointOffset = context.sphereStart - edgeStart;
		const float edgeVelocityRatio =
			Vector3DotProduct(context.sphereDisplacement, edge) / edgeLengthSquared;
		const float edgeOffsetRatio =
			Vector3DotProduct(pointOffset, edge) / edgeLengthSquared;
		const Vector3 perpendicularVelocity =
			context.sphereDisplacement - edge * edgeVelocityRatio;
		const Vector3 perpendicularOffset =
			pointOffset - edge * edgeOffsetRatio;
		const float radiusSquared = context.sphereRadius * context.sphereRadius;
		const float a = Vector3LengthSqr(perpendicularVelocity);
		const float b = 2.0f * Vector3DotProduct(perpendicularOffset, perpendicularVelocity);
		const float c = Vector3LengthSqr(perpendicularOffset) - radiusSquared;
		const std::optional<float> root = getEarliestQuadraticRoot(
			a,
			b,
			c,
			context.startDt,
			context.endDt
		);
		if (!root)
			return;

		const Vector3 sphereCenter = context.sphereStart + context.sphereDisplacement * *root;
		const Vector3 closestPoint = closestPointOnSegment(sphereCenter, edgeStart, edgeEnd);
		const float edgeRatio = Vector3DotProduct(
			closestPoint - edgeStart,
			edge
		) / edgeLengthSquared;
		if (edgeRatio < -epsilon || edgeRatio > 1.0f + epsilon)
			return;

		considerHit(
			context,
			*root,
			closestPoint,
			sphereCenter - closestPoint
		);
	}

	void testTriangle(
		SweepContext &context,
		const CollisionTriangle &localTriangle
	)
	{
		const CollisionTriangle triangle = transformTriangle(
			localTriangle,
			context.baseTransform
		);
		const Vector3 normal = Vector3Normalize(Vector3CrossProduct(
			triangle.b - triangle.a,
			triangle.c - triangle.a
		));
		if (Vector3LengthSqr(normal) < epsilon)
			return;

		const Vector3 initialClosestPoint = closestPointOnTriangle(context.sphereStart, triangle);
		if (Vector3DistanceSqr(context.sphereStart, initialClosestPoint) <=
			context.sphereRadius * context.sphereRadius + epsilon)
		{
			considerHit(
				context,
				context.startDt,
				initialClosestPoint,
				context.sphereStart - initialClosestPoint
			);
			return;
		}

		const float initialPlaneDistance = Vector3DotProduct(
			context.sphereStart - triangle.a,
			normal
		);
		const float planeDisplacement = Vector3DotProduct(context.sphereDisplacement, normal);
		for (float side : {-1.0f, 1.0f})
		{
			if (std::fabs(planeDisplacement) < epsilon)
				continue;
			const float targetDistance = side * context.sphereRadius;
			const float collisionDt =
				(targetDistance - initialPlaneDistance) / planeDisplacement;
			if (collisionDt < context.startDt - epsilon || collisionDt > context.endDt + epsilon)
				continue;

			const Vector3 sphereCenter =
				context.sphereStart + context.sphereDisplacement * collisionDt;
			const Vector3 surfacePoint =
				sphereCenter - normal * targetDistance;
			if (pointInsideTriangle(surfacePoint, triangle, normal))
				considerHit(context, collisionDt, surfacePoint, normal * side);
		}

		testMovingPointAgainstEdge(context, triangle.a, triangle.b, normal);
		testMovingPointAgainstEdge(context, triangle.b, triangle.c, normal);
		testMovingPointAgainstEdge(context, triangle.c, triangle.a, normal);
		testMovingPointAgainstSphere(context, triangle.a, normal);
		testMovingPointAgainstSphere(context, triangle.b, normal);
		testMovingPointAgainstSphere(context, triangle.c, normal);
	}

	void visitBvhNode(SweepContext &context, int nodeIndex)
	{
		COLLISION_DIAG_INC(bvhNodesVisited);
		if (nodeIndex < 0)
			return;

		const CollisionBvhNode &node = context.mesh.bvh[static_cast<std::size_t>(nodeIndex)];
		const float nodeEndDt = context.earliestHit
			? context.earliestHit->collisionDt
			: context.endDt;
		const BoundingBox worldBounds = expandBounds(
			transformBounds(node.bounds, context.baseTransform),
			context.sphereRadius
		);
		if (!sweptPointIntersectsBounds(
			context.sphereStart,
			context.sphereDisplacement,
			worldBounds,
			context.startDt,
			nodeEndDt
		))
			return;

		if (node.leftChild < 0 && node.rightChild < 0)
		{
			for (std::size_t offset = 0; offset < node.triangleCount; ++offset)
				testTriangle(context, context.mesh.triangles[node.firstTriangle + offset]);
			return;
		}

		visitBvhNode(context, node.leftChild);
		visitBvhNode(context, node.rightChild);
	}

	bool testTriangleTriangle(
		const CollisionTriangle &tA,
		const CollisionTriangle &tB
	)
	{
		const Vector3 edgeA[3] = { tA.b - tA.a, tA.c - tA.b, tA.a - tA.c };
		const Vector3 edgeB[3] = { tB.b - tB.a, tB.c - tB.b, tB.a - tB.c };
		const Vector3 normalA = Vector3CrossProduct(edgeA[0], edgeA[1]);
		const Vector3 normalB = Vector3CrossProduct(edgeB[0], edgeB[1]);
		if (Vector3LengthSqr(normalA) < epsilon || Vector3LengthSqr(normalB) < epsilon)
			return false;

		auto isSeparated = [](const Vector3 &axis, const CollisionTriangle &tri1, const CollisionTriangle &tri2) -> bool
		{
			const float p1a = Vector3DotProduct(tri1.a, axis);
			const float p1b = Vector3DotProduct(tri1.b, axis);
			const float p1c = Vector3DotProduct(tri1.c, axis);
			const float min1 = std::min(p1a, std::min(p1b, p1c));
			const float max1 = std::max(p1a, std::max(p1b, p1c));

			const float p2a = Vector3DotProduct(tri2.a, axis);
			const float p2b = Vector3DotProduct(tri2.b, axis);
			const float p2c = Vector3DotProduct(tri2.c, axis);
			const float min2 = std::min(p2a, std::min(p2b, p2c));
			const float max2 = std::max(p2a, std::max(p2b, p2c));

			return (min1 > max2 + epsilon) || (min2 > max1 + epsilon);
		};

		if (isSeparated(normalA, tA, tB))
			return false;
		if (isSeparated(normalB, tA, tB))
			return false;

		const Vector3 normalCross = Vector3CrossProduct(normalA, normalB);
		if (Vector3LengthSqr(normalCross) < epsilon)
		{
			for (int i = 0; i < 3; ++i)
			{
				const Vector3 axis = Vector3CrossProduct(edgeA[i], normalA);
				if (Vector3LengthSqr(axis) >= epsilon && isSeparated(axis, tA, tB))
					return false;
			}
			for (int j = 0; j < 3; ++j)
			{
				const Vector3 axis = Vector3CrossProduct(edgeB[j], normalB);
				if (Vector3LengthSqr(axis) >= epsilon && isSeparated(axis, tA, tB))
					return false;
			}
			return true;
		}

		for (int i = 0; i < 3; ++i)
		{
			for (int j = 0; j < 3; ++j)
			{
				const Vector3 axis = Vector3CrossProduct(edgeA[i], edgeB[j]);
				if (Vector3LengthSqr(axis) < epsilon)
					continue;
				if (isSeparated(axis, tA, tB))
					return false;
			}
		}
		return true;
	}

	bool intersectBvhNodes(
		const CollisionModel &meshA,
		int nodeAIndex,
		const Matrix &transformA,
		const CollisionModel &meshB,
		int nodeBIndex,
		const Matrix &transformB,
		CollisionHit &outHit
	)
	{
		if (nodeAIndex < 0 || nodeBIndex < 0)
			return false;

		const CollisionBvhNode &nodeA = meshA.bvh[static_cast<std::size_t>(nodeAIndex)];
		const CollisionBvhNode &nodeB = meshB.bvh[static_cast<std::size_t>(nodeBIndex)];

		const BoundingBox worldBoundsA = transformBounds(nodeA.bounds, transformA);
		const BoundingBox worldBoundsB = transformBounds(nodeB.bounds, transformB);

		if (!CheckCollisionBoxes(worldBoundsA, worldBoundsB))
			return false;

		const bool isLeafA = (nodeA.leftChild < 0 && nodeA.rightChild < 0);
		const bool isLeafB = (nodeB.leftChild < 0 && nodeB.rightChild < 0);

		if (isLeafA && isLeafB)
		{
			for (std::size_t i = 0; i < nodeA.triangleCount; ++i)
			{
				const CollisionTriangle triA = transformTriangle(
					meshA.triangles[nodeA.firstTriangle + i],
					transformA
				);
				for (std::size_t j = 0; j < nodeB.triangleCount; ++j)
				{
					const CollisionTriangle triB = transformTriangle(
						meshB.triangles[nodeB.firstTriangle + j],
						transformB
					);
					if (testTriangleTriangle(triA, triB))
					{
						outHit.contactPoint = (triA.a + triA.b + triA.c + triB.a + triB.b + triB.c) * (1.0f / 6.0f);
						const Vector3 normalA = Vector3Normalize(Vector3CrossProduct(triA.b - triA.a, triA.c - triA.a));
						outHit.contactNormal = getSafeNormal(normalA, Vector3{0.0f, 1.0f, 0.0f});
						return true;
					}
				}
			}
			return false;
		}

		if (isLeafA)
		{
			if (intersectBvhNodes(meshA, nodeAIndex, transformA, meshB, nodeB.leftChild, transformB, outHit))
				return true;
			return intersectBvhNodes(meshA, nodeAIndex, transformA, meshB, nodeB.rightChild, transformB, outHit);
		}

		if (isLeafB)
		{
			if (intersectBvhNodes(meshA, nodeA.leftChild, transformA, meshB, nodeBIndex, transformB, outHit))
				return true;
			return intersectBvhNodes(meshA, nodeA.rightChild, transformA, meshB, nodeBIndex, transformB, outHit);
		}

		const Vector3 extentA = worldBoundsA.max - worldBoundsA.min;
		const Vector3 extentB = worldBoundsB.max - worldBoundsB.min;
		const float sizeA = extentA.x * extentA.y * extentA.z;
		const float sizeB = extentB.x * extentB.y * extentB.z;

		if (sizeA >= sizeB)
		{
			if (intersectBvhNodes(meshA, nodeA.leftChild, transformA, meshB, nodeBIndex, transformB, outHit))
				return true;
			return intersectBvhNodes(meshA, nodeA.rightChild, transformA, meshB, nodeBIndex, transformB, outHit);
		}

		if (intersectBvhNodes(meshA, nodeAIndex, transformA, meshB, nodeB.leftChild, transformB, outHit))
			return true;
		return intersectBvhNodes(meshA, nodeAIndex, transformA, meshB, nodeB.rightChild, transformB, outHit);
	}
}

std::optional<CollisionHit> sweepSphereAgainstMesh(
	const CollisionModel &mesh,
	const CollisionMeshInstance &meshInstance,
	const Vector3 &spherePreviousPosition,
	const Vector3 &sphereDisplacement,
	float sphereRadius,
	const CollisionInterval &broadPhaseInterval
)
{
	if (!willCollide(broadPhaseInterval, 1.0f))
		return std::nullopt;
	if (mesh.bvh.empty() || sphereRadius < 0.0f)
		return std::nullopt;

	const float startDt = std::max(broadPhaseInterval.collisionStartDt, 0.0f);
	const float endDt = std::min(broadPhaseInterval.collisionEndDt, 1.0f);
	if (startDt > endDt)
		return std::nullopt;

	COLLISION_DIAG_INC(sweepSphereCalls);
	COLLISION_DIAG_TIME_START(sweepStart);
	const Vector3 meshStart = getMeshStart(meshInstance);
	const Vector3 meshDisplacement =
		meshInstance.currentPosition - meshInstance.previousPosition;
	SweepContext context{
		mesh,
		getBaseTransform(mesh, meshInstance),
		meshStart,
		meshDisplacement,
		spherePreviousPosition - meshStart,
		sphereDisplacement - meshDisplacement,
		sphereRadius,
		startDt,
		endDt,
		std::nullopt
	};

	// 1. Traverse BVH first (O(log N))
	visitBvhNode(context, 0);
	if (context.earliestHit && context.earliestHit->collisionDt <= context.startDt)
	{
		COLLISION_DIAG_INC(bvhSurfaceHits);
		COLLISION_DIAG_TIME_RECORD(sweepSphereTotalNanos, sweepStart);
		return context.earliestHit;
	}

	// 2. Fallback containment check only if no surface contact was made
	if (!context.earliestHit && isPointInsideMesh(context))
	{
		considerHit(
			context,
			context.startDt,
			context.sphereStart,
			Vector3{0.0f, 1.0f, 0.0f}
		);
		COLLISION_DIAG_TIME_RECORD(sweepSphereTotalNanos, sweepStart);
		return context.earliestHit;
	}

	if (context.earliestHit) {
		COLLISION_DIAG_INC(bvhSurfaceHits);
	}
	COLLISION_DIAG_TIME_RECORD(sweepSphereTotalNanos, sweepStart);
	return context.earliestHit;
}

std::optional<CollisionHit> testMeshAgainstMesh(
	const CollisionModel &meshA,
	const CollisionMeshInstance &instanceA,
	const CollisionModel &meshB,
	const CollisionMeshInstance &instanceB,
	const CollisionInterval &broadPhaseInterval
)
{
	if (!willCollide(broadPhaseInterval, 1.0f))
		return std::nullopt;
	if (meshA.bvh.empty() || meshB.bvh.empty())
		return std::nullopt;

	const float startDt = std::max(broadPhaseInterval.collisionStartDt, 0.0f);
	const float endDt = std::min(broadPhaseInterval.collisionEndDt, 1.0f);
	if (startDt > endDt)
		return std::nullopt;

	const Matrix baseTransformA = getBaseTransform(meshA, instanceA);
	const Vector3 meshStartA = getMeshStart(instanceA);
	const Vector3 meshDispA = instanceA.currentPosition - instanceA.previousPosition;

	const Matrix baseTransformB = getBaseTransform(meshB, instanceB);
	const Vector3 meshStartB = getMeshStart(instanceB);
	const Vector3 meshDispB = instanceB.currentPosition - instanceB.previousPosition;

	auto checkAtTime = [&](float t, CollisionHit &hit) -> bool {
		const Vector3 posA = meshStartA + meshDispA * t;
		const Vector3 posB = meshStartB + meshDispB * t;
		const Matrix worldA = MatrixMultiply(baseTransformA, MatrixTranslate(posA.x, posA.y, posA.z));
		const Matrix worldB = MatrixMultiply(baseTransformB, MatrixTranslate(posB.x, posB.y, posB.z));
		const BoundingBox rootA = transformBounds(meshA.bvh[0].bounds, worldA);
		const BoundingBox rootB = transformBounds(meshB.bvh[0].bounds, worldB);
		if (!CheckCollisionBoxes(rootA, rootB))
			return false;
		hit.collisionDt = t;
		return intersectBvhNodes(meshA, 0, worldA, meshB, 0, worldB, hit);
	};

	CollisionHit hitStart;
	if (checkAtTime(startDt, hitStart))
		return hitStart;

	if (Vector3LengthSqr(meshDispA) < epsilon && Vector3LengthSqr(meshDispB) < epsilon)
		return std::nullopt;

	CollisionHit hitEnd;
	if (!checkAtTime(endDt, hitEnd))
		return std::nullopt;

	float low = startDt;
	float high = endDt;
	CollisionHit earliestHit = hitEnd;
	for (int iter = 0; iter < 5; ++iter)
	{
		const float mid = (low + high) * 0.5f;
		CollisionHit hitMid;
		if (checkAtTime(mid, hitMid))
		{
			earliestHit = hitMid;
			high = mid;
		}
		else
		{
			low = mid;
		}
	}
	return earliestHit;
}
