#include "systems.hpp"
#include "game_context.hpp"
#include "events.hpp"
#include "collision_algorithm.hpp"
#include "debug/collision_debug.hpp"
#include "components/physics.hpp"
#include "components/collision.hpp"
#include "components/anchor.hpp"
#include "components/render.hpp"
#include "components/weapon.hpp"
#include "components/identity.hpp"
#include "utils/algorithm_utils.hpp"

#include <algorithm>
#include <vector>
#include <iostream>

namespace {
	struct EntityData {
		entt::entity id;
		Vector3 pos;
		Vector3 vel;
		float rad;
		float maxReach;
		float minX;
		float maxX;
		float minY;
		float maxY;
		float minZ;
		float maxZ;
		int faction;
		entt::entity assemblyRoot;
		entt::entity ownerRoot;
		const CollisionBodyModel *collisionBodyModel;
		const RenderBody *renderBody;
	};

	constexpr float CELL_SIZE = 120.0f;
	constexpr float INV_CELL_SIZE = 1.0f / CELL_SIZE;
	constexpr uint32_t HASH_TABLE_SIZE = 2048;
	constexpr uint32_t HASH_TABLE_MASK = HASH_TABLE_SIZE - 1;

	inline uint32_t hashGridCell(int cx, int cy, int cz) {
		constexpr uint32_t p1 = 73856093u;
		constexpr uint32_t p2 = 19349663u;
		constexpr uint32_t p3 = 83492791u;
		return (static_cast<uint32_t>(cx) * p1) ^ (static_cast<uint32_t>(cy) * p2) ^ (static_cast<uint32_t>(cz) * p3);
	}

	struct GridEntry {
		uint32_t cellHash;
		uint32_t targetIndex;
		int32_t next;
	};

	struct MeshCollisionResult {
		bool usesMeshNarrowPhase;
		std::optional<CollisionHit> hit;
	};

	bool usesMeshCollision(const EntityData &entity)
	{
		return entity.collisionBodyModel != nullptr && entity.renderBody != nullptr;
	}

	struct OBB {
		Vector3 center;
		Vector3 axes[3];
		Vector3 extents; // half-widths
	};

	OBB getEntityOBB(const GameContext &context, const EntityData &entity, float t = 0.0f)
	{
		const CollisionModel &model = context.collisionBodyManager.getCollisionModel(
			entity.collisionBodyModel->modelID
		);
		const Vector3 currentPos = entity.pos + entity.vel * t;
		const Quaternion rot = entity.renderBody->rotation;
		const Vector3 scale = entity.renderBody->scale;

		const Vector3 boxMin = model.bounds.min;
		const Vector3 boxMax = model.bounds.max;
		const Vector3 localCenter = (boxMin + boxMax) * 0.5f;
		const Vector3 extents = (boxMax - boxMin) * 0.5f * scale;

		const Vector3 translationOffset = entity.renderBody->translation;
		const Vector3 center = currentPos + Vector3RotateByQuaternion(translationOffset + localCenter * scale, rot);

		const Matrix rotMat = QuaternionToMatrix(rot);
		const Vector3 axes[3] = {
			Vector3{rotMat.m0, rotMat.m1, rotMat.m2},
			Vector3{rotMat.m4, rotMat.m5, rotMat.m6},
			Vector3{rotMat.m8, rotMat.m9, rotMat.m10}
		};

		return OBB{center, {axes[0], axes[1], axes[2]}, extents};
	}

	bool testOBBOverlap(const OBB &a, const OBB &b)
	{
		constexpr float epsilon = 1e-5f;
		Matrix R;
		Matrix absR;
		const Vector3 t = b.center - a.center;
		const Vector3 tA = {
			Vector3DotProduct(t, a.axes[0]),
			Vector3DotProduct(t, a.axes[1]),
			Vector3DotProduct(t, a.axes[2])
		};

		for (int i = 0; i < 3; ++i) {
			for (int j = 0; j < 3; ++j) {
				const float dot = Vector3DotProduct(a.axes[i], b.axes[j]);
				*(&R.m0 + i * 4 + j) = dot;
				*(&absR.m0 + i * 4 + j) = std::fabs(dot) + epsilon;
			}
		}

		// Test axes L = A0, A1, A2
		for (int i = 0; i < 3; ++i) {
			const float ra = (&a.extents.x)[i];
			const float rb = b.extents.x * (&absR.m0)[i * 4 + 0] +
			                 b.extents.y * (&absR.m0)[i * 4 + 1] +
			                 b.extents.z * (&absR.m0)[i * 4 + 2];
			if (std::fabs((&tA.x)[i]) > ra + rb) return false;
		}

		// Test axes L = B0, B1, B2
		for (int j = 0; j < 3; ++j) {
			const float ra = a.extents.x * (&absR.m0)[0 * 4 + j] +
			                 a.extents.y * (&absR.m0)[1 * 4 + j] +
			                 a.extents.z * (&absR.m0)[2 * 4 + j];
			const float rb = (&b.extents.x)[j];
			const float tB = tA.x * (&R.m0)[0 * 4 + j] +
			                 tA.y * (&R.m0)[1 * 4 + j] +
			                 tA.z * (&R.m0)[2 * 4 + j];
			if (std::fabs(tB) > ra + rb) return false;
		}

		// Test 9 cross products A_i x B_j
		if (std::fabs(tA.z * R.m4 - tA.y * R.m8) >
		    a.extents.y * absR.m8 + a.extents.z * absR.m4 +
		    b.extents.y * absR.m2 + b.extents.z * absR.m1) return false;

		if (std::fabs(tA.z * R.m5 - tA.y * R.m9) >
		    a.extents.y * absR.m9 + a.extents.z * absR.m5 +
		    b.extents.x * absR.m2 + b.extents.z * absR.m0) return false;

		if (std::fabs(tA.z * R.m6 - tA.y * R.m10) >
		    a.extents.y * absR.m10 + a.extents.z * absR.m6 +
		    b.extents.x * absR.m1 + b.extents.y * absR.m0) return false;

		if (std::fabs(tA.x * R.m8 - tA.z * R.m0) >
		    a.extents.x * absR.m8 + a.extents.z * absR.m0 +
		    b.extents.y * absR.m6 + b.extents.z * absR.m5) return false;

		if (std::fabs(tA.x * R.m9 - tA.z * R.m1) >
		    a.extents.x * absR.m9 + a.extents.z * absR.m1 +
		    b.extents.x * absR.m6 + b.extents.z * absR.m4) return false;

		if (std::fabs(tA.x * R.m10 - tA.z * R.m2) >
		    a.extents.x * absR.m10 + a.extents.z * absR.m2 +
		    b.extents.x * absR.m5 + b.extents.y * absR.m4) return false;

		if (std::fabs(tA.y * R.m0 - tA.x * R.m4) >
		    a.extents.x * absR.m4 + a.extents.y * absR.m0 +
		    b.extents.y * absR.m10 + b.extents.z * absR.m9) return false;

		if (std::fabs(tA.y * R.m1 - tA.x * R.m5) >
		    a.extents.x * absR.m5 + a.extents.y * absR.m1 +
		    b.extents.x * absR.m10 + b.extents.z * absR.m8) return false;

		if (std::fabs(tA.y * R.m2 - tA.x * R.m6) >
		    a.extents.x * absR.m6 + a.extents.y * absR.m2 +
		    b.extents.x * absR.m9 + b.extents.y * absR.m8) return false;

		return true;
	}

	MeshCollisionResult processMeshCollision(
		const GameContext &context,
		const EntityData &A,
		const EntityData &B,
		const CollisionInterval &interval
	)
	{
		const bool AUsesMesh = usesMeshCollision(A);
		const bool BUsesMesh = usesMeshCollision(B);
		if (!AUsesMesh && !BUsesMesh)
		{
			return MeshCollisionResult{false, std::nullopt};
		}

		const EntityData *meshEntity = nullptr;
		const EntityData *sphereEntity = nullptr;
		if (AUsesMesh && BUsesMesh)
		{
			const float checkTime = std::max(interval.collisionStartDt, 0.0f);
			const OBB obbA = getEntityOBB(context, A, checkTime);
			const OBB obbB = getEntityOBB(context, B, checkTime);
			if (!testOBBOverlap(obbA, obbB))
			{
				return MeshCollisionResult{true, std::nullopt};
			}

			meshEntity = (A.rad >= B.rad) ? &A : &B;
			sphereEntity = (A.rad >= B.rad) ? &B : &A;
		}
		else
		{
			meshEntity = AUsesMesh ? &A : &B;
			sphereEntity = AUsesMesh ? &B : &A;

			const float t0 = std::max(interval.collisionStartDt, 0.0f);
			const float t1 = std::min(interval.collisionEndDt, 1.0f);
			const float midTime = (t0 + t1) * 0.5f;
			const float halfDt = (t1 - t0) * 0.5f;

			const OBB obbMesh = getEntityOBB(context, *meshEntity, midTime);
			const Vector3 sphereCenter = sphereEntity->pos + sphereEntity->vel * midTime;
			const Vector3 extents = {
				sphereEntity->rad + std::fabs(sphereEntity->vel.x) * halfDt,
				sphereEntity->rad + std::fabs(sphereEntity->vel.y) * halfDt,
				sphereEntity->rad + std::fabs(sphereEntity->vel.z) * halfDt
			};
			const OBB obbSphere{sphereCenter, {Vector3{1,0,0}, Vector3{0,1,0}, Vector3{0,0,1}}, extents};
			if (!testOBBOverlap(obbMesh, obbSphere))
			{
				return MeshCollisionResult{true, std::nullopt};
			}
		}
		const CollisionModel &collisionModel = context.collisionBodyManager.getCollisionModel(
			meshEntity->collisionBodyModel->modelID
		);
		const CollisionMeshInstance meshInstance{
			meshEntity->pos,
			meshEntity->pos + meshEntity->vel,
			meshEntity->renderBody->translation,
			meshEntity->renderBody->scale,
			meshEntity->renderBody->rotation
		};
		const std::optional<CollisionHit> hit = sweepSphereAgainstMesh(
			collisionModel,
			meshInstance,
			sphereEntity->pos,
			sphereEntity->vel,
			sphereEntity->rad,
			interval
		);
		return MeshCollisionResult{true, hit};
	}
}

void systems::DetectEntityCollision::update(GameContext& context, float dt) {
	constexpr float LARGE_TARGET_RADIUS = 50.0f;
	std::vector<EntityData> targets;
	std::vector<EntityData> largeTargets;
	std::vector<EntityData> projectiles;
	targets.reserve(128);
	largeTargets.reserve(8);
	projectiles.reserve(1024);

	for (auto [entity, position, body] : context.registry.view<Position, CollisionBody>().each()) {
		const auto [collisionBodyModel, renderBody, assembly, owner] =
			context.registry.try_get<CollisionBodyModel, RenderBody, collision::Assembly, identity::Owner>(entity);

		const Vector3 velocity = position.value - position.prevValue;
		const bool isBullet = context.registry.any_of<tag::Bullet>(entity);
		const int faction = isBullet ? 1 : 0;
		float effectiveRadius = body.radius;
		if (collisionBodyModel != nullptr && renderBody != nullptr)
		{
			const float proxyRadius = context.collisionBodyManager.getCollisionRadius(
				collisionBodyModel->modelID,
				renderBody->translation,
				renderBody->scale,
				renderBody->rotation
			);
			effectiveRadius = std::max(effectiveRadius, proxyRadius);
		}

		const entt::entity assemblyRoot = assembly ? assembly->root : entt::null;
		const entt::entity ownerRoot = owner ? owner->root : entt::null;

		const float velLen = Vector3Length(velocity);
		const float x0 = position.prevValue.x;
		const float x1 = position.prevValue.x + velocity.x;
		const float minX = std::min(x0, x1) - effectiveRadius;
		const float maxX = std::max(x0, x1) + effectiveRadius;

		const float y0 = position.prevValue.y;
		const float y1 = position.prevValue.y + velocity.y;
		const float minY = std::min(y0, y1) - effectiveRadius;
		const float maxY = std::max(y0, y1) + effectiveRadius;

		const float z0 = position.prevValue.z;
		const float z1 = position.prevValue.z + velocity.z;
		const float minZ = std::min(z0, z1) - effectiveRadius;
		const float maxZ = std::max(z0, z1) + effectiveRadius;
		EntityData ed{
			entity,
			position.prevValue,
			velocity,
			effectiveRadius,
			effectiveRadius + velLen,
			minX,
			maxX,
			minY,
			maxY,
			minZ,
			maxZ,
			faction,
			assemblyRoot,
			ownerRoot,
			collisionBodyModel,
			renderBody
		};

		if (isBullet) {
			projectiles.emplace_back(std::move(ed));
		} else if (effectiveRadius > LARGE_TARGET_RADIUS) {
			largeTargets.emplace_back(std::move(ed));
		} else {
			targets.emplace_back(std::move(ed));
		}
	}

	int32_t head[HASH_TABLE_SIZE];
	std::fill_n(head, HASH_TABLE_SIZE, -1);
	std::vector<GridEntry> entries;
	entries.reserve(targets.size() * 4);

	for (std::size_t i = 0; i < targets.size(); ++i) {
		const auto &tgt = targets[i];
		const int minCx = static_cast<int>(std::floor(tgt.minX * INV_CELL_SIZE));
		const int maxCx = static_cast<int>(std::floor(tgt.maxX * INV_CELL_SIZE));
		const int minCy = static_cast<int>(std::floor(tgt.minY * INV_CELL_SIZE));
		const int maxCy = static_cast<int>(std::floor(tgt.maxY * INV_CELL_SIZE));
		const int minCz = static_cast<int>(std::floor(tgt.minZ * INV_CELL_SIZE));
		const int maxCz = static_cast<int>(std::floor(tgt.maxZ * INV_CELL_SIZE));
		for (int cx = minCx; cx <= maxCx; ++cx) {
			for (int cy = minCy; cy <= maxCy; ++cy) {
				for (int cz = minCz; cz <= maxCz; ++cz) {
					const uint32_t h = hashGridCell(cx, cy, cz);
					const uint32_t bucket = h & HASH_TABLE_MASK;
					entries.push_back(GridEntry{h, static_cast<uint32_t>(i), head[bucket]});
					head[bucket] = static_cast<int32_t>(entries.size() - 1);
				}
			}
		}
	}

	std::vector<uint32_t> targetQueryStamp(targets.size(), 0);
	uint32_t currentQueryId = 0;

	auto testPair = [&](const EntityData &A, const EntityData &B) {
		COLLISION_DIAG_INC(testPairCalls);

		const float dx = A.pos.x - B.pos.x;
		const float dy = A.pos.y - B.pos.y;
		const float dz = A.pos.z - B.pos.z;
		const float maxDist = A.maxReach + B.maxReach;
		if (dx * dx + dy * dy + dz * dz > maxDist * maxDist)
		{
			COLLISION_DIAG_INC(distanceRejects);
			return;
		}

		if (A.assemblyRoot != entt::null && A.assemblyRoot == B.assemblyRoot)
			return;
		if (A.ownerRoot != entt::null && (A.ownerRoot == B.id || A.ownerRoot == B.assemblyRoot))
			return;
		if (B.ownerRoot != entt::null && (B.ownerRoot == A.id || B.ownerRoot == A.assemblyRoot))
			return;
		if (A.ownerRoot != entt::null && A.ownerRoot == B.ownerRoot)
			return;

		const float combinedRadius = A.rad + B.rad;
		std::optional<CollisionInterval> interval = calculateCollisionInterval(
			A.pos,
			A.vel,
			B.pos,
			B.vel,
			combinedRadius
		);
		if (!willCollide(interval, 1.0f))
			return;

		COLLISION_DIAG_INC(broadphaseIntervalPasses);

		const MeshCollisionResult meshCollision = processMeshCollision(context, A, B, *interval);
		if (meshCollision.usesMeshNarrowPhase && !meshCollision.hit)
			return;

		const float collisionDt = meshCollision.hit
			? meshCollision.hit->collisionDt
			: std::max(interval->collisionStartDt, 0.0f);
		context.dispatcher.enqueue<event::CollisionEvent>(event::CollisionEvent{
			&context,
			event::CollisionParty{A.id, A.pos + A.vel * collisionDt, A.vel / dt},
			event::CollisionParty{B.id, B.pos + B.vel * collisionDt, B.vel / dt},
			dt,
			collisionDt}
		);
	};

	// 1a. Targets vs Targets (Regular via 3D Spatial Grid)
	for (std::size_t i = 0; i < targets.size(); ++i) {
		currentQueryId++;
		const auto &tgtA = targets[i];
		const int minCx = static_cast<int>(std::floor(tgtA.minX * INV_CELL_SIZE));
		const int maxCx = static_cast<int>(std::floor(tgtA.maxX * INV_CELL_SIZE));
		const int minCy = static_cast<int>(std::floor(tgtA.minY * INV_CELL_SIZE));
		const int maxCy = static_cast<int>(std::floor(tgtA.maxY * INV_CELL_SIZE));
		const int minCz = static_cast<int>(std::floor(tgtA.minZ * INV_CELL_SIZE));
		const int maxCz = static_cast<int>(std::floor(tgtA.maxZ * INV_CELL_SIZE));

		for (int cx = minCx; cx <= maxCx; ++cx) {
			for (int cy = minCy; cy <= maxCy; ++cy) {
				for (int cz = minCz; cz <= maxCz; ++cz) {
					const uint32_t h = hashGridCell(cx, cy, cz);
					const uint32_t bucket = h & HASH_TABLE_MASK;
					for (int32_t e = head[bucket]; e != -1; e = entries[e].next) {
						if (entries[e].cellHash != h) continue;
						const uint32_t j = entries[e].targetIndex;
						if (j <= static_cast<uint32_t>(i)) continue;
						if (targetQueryStamp[j] == currentQueryId) continue;
						targetQueryStamp[j] = currentQueryId;
						testPair(tgtA, targets[j]);
					}
				}
			}
		}
	}

	// 1b. Regular Targets vs Large Targets
	for (const auto &large : largeTargets) {
		for (const auto &tgt : targets) {
			if (tgt.maxZ < large.minZ || tgt.minZ > large.maxZ) continue;
			if (tgt.maxX < large.minX || tgt.minX > large.maxX) continue;
			if (tgt.maxY < large.minY || tgt.minY > large.maxY) continue;
			testPair(large, tgt);
		}
	}

	// 1c. Large Targets vs Large Targets
	for (std::size_t i = 0; i < largeTargets.size(); ++i) {
		for (std::size_t j = i + 1; j < largeTargets.size(); ++j) {
			testPair(largeTargets[i], largeTargets[j]);
		}
	}

	// 2. Projectiles vs Targets (zero bullet-bullet checks!)
	for (const auto &proj : projectiles) {
		currentQueryId++;
		const int minCx = static_cast<int>(std::floor(proj.minX * INV_CELL_SIZE));
		const int maxCx = static_cast<int>(std::floor(proj.maxX * INV_CELL_SIZE));
		const int minCy = static_cast<int>(std::floor(proj.minY * INV_CELL_SIZE));
		const int maxCy = static_cast<int>(std::floor(proj.maxY * INV_CELL_SIZE));
		const int minCz = static_cast<int>(std::floor(proj.minZ * INV_CELL_SIZE));
		const int maxCz = static_cast<int>(std::floor(proj.maxZ * INV_CELL_SIZE));

		for (int cx = minCx; cx <= maxCx; ++cx) {
			for (int cy = minCy; cy <= maxCy; ++cy) {
				for (int cz = minCz; cz <= maxCz; ++cz) {
					const uint32_t h = hashGridCell(cx, cy, cz);
					const uint32_t bucket = h & HASH_TABLE_MASK;
					for (int32_t e = head[bucket]; e != -1; e = entries[e].next) {
						if (entries[e].cellHash != h) continue;
						const uint32_t j = entries[e].targetIndex;
						if (targetQueryStamp[j] == currentQueryId) continue;
						targetQueryStamp[j] = currentQueryId;
						testPair(proj, targets[j]);
					}
				}
			}
		}

		for (const auto &large : largeTargets) {
			if (proj.maxZ < large.minZ || proj.minZ > large.maxZ)
				continue;
			if (proj.maxX < large.minX || proj.minX > large.maxX)
				continue;
			if (proj.maxY < large.minY || proj.minY > large.maxY)
				continue;
			testPair(proj, large);
		}
	}
}

