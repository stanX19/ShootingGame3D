#ifndef COLLISION_ALGORITHM_HPP
#define COLLISION_ALGORITHM_HPP

#include "collision_body_manager.hpp"
#include "utils.hpp"

#include <optional>
#include <chrono>

#define ENABLE_COLLISION_DIAGNOSTICS 1

#if ENABLE_COLLISION_DIAGNOSTICS
struct CollisionDiagnosticStats {
	uint64_t testPairCalls = 0;
	uint64_t distanceRejects = 0;
	uint64_t broadphaseIntervalPasses = 0;
	uint64_t sweepSphereCalls = 0;
	uint64_t bvhNodesVisited = 0;
	uint64_t bvhSurfaceHits = 0;
	uint64_t pointInsideMeshCalls = 0;
	uint64_t pointInsideMeshAabbRejects = 0;
	uint64_t pointInsideMeshLoops = 0;
	uint64_t pointInsideMeshTrianglesEvaluated = 0;
	uint64_t pointInsideMeshTotalNanos = 0;
	uint64_t sweepSphereTotalNanos = 0;

	void reset() { *this = CollisionDiagnosticStats{}; }
};
extern CollisionDiagnosticStats g_collisionDiagnosticStats;

#define COLLISION_DIAG_INC(field) (++g_collisionDiagnosticStats.field)
#define COLLISION_DIAG_ADD(field, val) (g_collisionDiagnosticStats.field += (val))
#define COLLISION_DIAG_TIME_START(var) const auto var = std::chrono::high_resolution_clock::now()
#define COLLISION_DIAG_TIME_RECORD(field, startVar) \
	(g_collisionDiagnosticStats.field += static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::high_resolution_clock::now() - (startVar)).count()))
#else
#define COLLISION_DIAG_INC(field) ((void)0)
#define COLLISION_DIAG_ADD(field, val) ((void)0)
#define COLLISION_DIAG_TIME_START(var) ((void)0)
#define COLLISION_DIAG_TIME_RECORD(field, startVar) ((void)0)
#endif

struct CollisionMeshInstance
{
	Vector3 previousPosition;
	Vector3 currentPosition;
	Vector3 translation;
	Vector3 scale;
	Quaternion rotation;
};

struct CollisionHit
{
	float collisionDt;
	Vector3 contactPoint;
	Vector3 contactNormal;
};

std::optional<CollisionHit> sweepSphereAgainstMesh(
	const CollisionModel &mesh,
	const CollisionMeshInstance &meshInstance,
	const Vector3 &spherePreviousPosition,
	const Vector3 &sphereDisplacement,
	float sphereRadius,
	const CollisionInterval &broadPhaseInterval
);

#endif
