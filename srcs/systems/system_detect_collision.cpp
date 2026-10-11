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
#include <cmath>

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
		entt::entity assemblyRoot;
		entt::entity ownerRoot;
		const collision::CollisionBodyModel *collisionBodyModel;
		const render::RenderBody *renderBody;
	};

	constexpr float CELL_SIZE = 120.0f;
	constexpr float INV_CELL_SIZE = 1.0f / CELL_SIZE;
	constexpr int MAX_CELL_SPAN = 6;
	constexpr uint32_t HASH_TABLE_SIZE = 2048;
	constexpr uint32_t HASH_TABLE_MASK = HASH_TABLE_SIZE - 1;

	inline uint32_t hashGridCell(int cx, int cy, int cz)
	{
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

	struct CellRange {
		int minCx;
		int maxCx;
		int minCy;
		int maxCy;
		int minCz;
		int maxCz;
	};

	inline CellRange getCellRange(const EntityData &ed)
	{
		if (!std::isfinite(ed.minX) || !std::isfinite(ed.maxX) ||
		    !std::isfinite(ed.minY) || !std::isfinite(ed.maxY) ||
		    !std::isfinite(ed.minZ) || !std::isfinite(ed.maxZ))
		{
			return CellRange{1, 0, 1, 0, 1, 0};
		}
		const int minCx = static_cast<int>(std::floor(ed.minX * INV_CELL_SIZE));
		const int maxCx = std::min(static_cast<int>(std::floor(ed.maxX * INV_CELL_SIZE)), minCx + MAX_CELL_SPAN);
		const int minCy = static_cast<int>(std::floor(ed.minY * INV_CELL_SIZE));
		const int maxCy = std::min(static_cast<int>(std::floor(ed.maxY * INV_CELL_SIZE)), minCy + MAX_CELL_SPAN);
		const int minCz = static_cast<int>(std::floor(ed.minZ * INV_CELL_SIZE));
		const int maxCz = std::min(static_cast<int>(std::floor(ed.maxZ * INV_CELL_SIZE)), minCz + MAX_CELL_SPAN);
		return CellRange{
			minCx, maxCx, minCy, maxCy, minCz, maxCz
		};
	}

	template <typename F>
	inline void iterateZCells(int cx, int cy, int minCz, int maxCz, F &&callback)
	{
		for (int cz = minCz; cz <= maxCz; ++cz)
		{
			callback(cx, cy, cz);
		}
	}

	template <typename F>
	inline void iterateYZCells(int cx, int minCy, int maxCy, int minCz, int maxCz, F &&callback)
	{
		for (int cy = minCy; cy <= maxCy; ++cy)
		{
			iterateZCells(cx, cy, minCz, maxCz, callback);
		}
	}

	template <typename F>
	inline void forEachCellInAABB(const CellRange &range, F &&callback)
	{
		if (range.minCx > range.maxCx || range.minCy > range.maxCy || range.minCz > range.maxCz)
			return;
		const int64_t totalCells = static_cast<int64_t>(range.maxCx - range.minCx + 1) *
		                           static_cast<int64_t>(range.maxCy - range.minCy + 1) *
		                           static_cast<int64_t>(range.maxCz - range.minCz + 1);
		if (totalCells <= 0 || totalCells > 512)
			return;
		for (int cx = range.minCx; cx <= range.maxCx; ++cx)
		{
			iterateYZCells(cx, range.minCy, range.maxCy, range.minCz, range.maxCz, callback);
		}
	}

	struct SpatialHashGrid {
		int32_t head[HASH_TABLE_SIZE];
		std::vector<GridEntry> entries;
		std::vector<uint32_t> queryStamp;
		uint32_t currentQueryId = 0;

		void reset(std::size_t targetCount)
		{
			std::fill_n(head, HASH_TABLE_SIZE, -1);
			entries.clear();
			entries.reserve(targetCount * 4);
			if (queryStamp.size() < targetCount)
			{
				queryStamp.resize(targetCount, 0);
			}
			if (currentQueryId >= 0xFFFFFFF0u)
			{
				std::fill(queryStamp.begin(), queryStamp.end(), 0);
				currentQueryId = 0;
			}
		}

		void insert(uint32_t targetIndex, const CellRange &range)
		{
			forEachCellInAABB(range, [&](int cx, int cy, int cz) {
				const uint32_t h = hashGridCell(cx, cy, cz);
				const uint32_t bucket = h & HASH_TABLE_MASK;
				entries.push_back(GridEntry{h, targetIndex, head[bucket]});
				head[bucket] = static_cast<int32_t>(entries.size() - 1);
			});
		}

		template <typename Filter, typename F>
		void queryFiltered(const CellRange &range, Filter &&filter, F &&callback)
		{
			currentQueryId++;
			forEachCellInAABB(range, [&](int cx, int cy, int cz) {
				const uint32_t h = hashGridCell(cx, cy, cz);
				const uint32_t bucket = h & HASH_TABLE_MASK;
				for (int32_t e = head[bucket]; e != -1; e = entries[e].next)
				{
					if (entries[e].cellHash != h)
						continue;
					const uint32_t j = entries[e].targetIndex;
					if (!filter(j))
						continue;
					if (queryStamp[j] == currentQueryId)
						continue;
					queryStamp[j] = currentQueryId;
					callback(j);
				}
			});
		}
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
	EntityData createEntityData(
		GameContext &context,
		entt::entity entity,
		const physics::Position &position,
		const collision::CollisionBody &body
	)
	{
		const auto [collisionBodyModel, renderBody, assembly, owner] =
			context.registry.try_get<collision::CollisionBodyModel, render::RenderBody, collision::Assembly, identity::Owner>(entity);

		const Vector3 velocity = position.value - position.prevValue;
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

		const float velLen = Vector3Length(velocity);
		const float x0 = position.prevValue.x;
		const float x1 = position.prevValue.x + velocity.x;
		const float y0 = position.prevValue.y;
		const float y1 = position.prevValue.y + velocity.y;
		const float z0 = position.prevValue.z;
		const float z1 = position.prevValue.z + velocity.z;

		return EntityData{
			entity,
			position.prevValue,
			velocity,
			effectiveRadius,
			effectiveRadius + velLen,
			std::min(x0, x1) - effectiveRadius,
			std::max(x0, x1) + effectiveRadius,
			std::min(y0, y1) - effectiveRadius,
			std::max(y0, y1) + effectiveRadius,
			std::min(z0, z1) - effectiveRadius,
			std::max(z0, z1) + effectiveRadius,
			assembly ? assembly->root : entt::null,
			owner ? owner->root : entt::null,
			collisionBodyModel,
			renderBody
		};
	}

	void classifyEntities(
		GameContext &context,
		std::vector<EntityData> &targets,
		std::vector<EntityData> &largeTargets,
		std::vector<EntityData> &projectiles
	)
	{
		constexpr float LARGE_TARGET_RADIUS = 50.0f;
		targets.clear();
		largeTargets.clear();
		projectiles.clear();

		for (auto [entity, position, body] : context.registry.view<physics::Position, collision::CollisionBody>().each())
		{
			EntityData ed = createEntityData(context, entity, position, body);
			if (context.registry.any_of<weapon::tag::Bullet>(entity))
			{
				projectiles.emplace_back(std::move(ed));
				continue;
			}
			const float spanX = ed.maxX - ed.minX;
			const float spanY = ed.maxY - ed.minY;
			const float spanZ = ed.maxZ - ed.minZ;
			if (ed.rad > LARGE_TARGET_RADIUS || spanX > LARGE_TARGET_RADIUS * 2.0f ||
			    spanY > LARGE_TARGET_RADIUS * 2.0f || spanZ > LARGE_TARGET_RADIUS * 2.0f)
			{
				largeTargets.emplace_back(std::move(ed));
				continue;
			}
			targets.emplace_back(std::move(ed));
		}
	}

	void dispatchCollisionPair(
		GameContext &context,
		const EntityData &A,
		const EntityData &B,
		float dt
	)
	{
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
		const std::optional<CollisionInterval> interval = calculateCollisionInterval(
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
			collisionDt
		});
	}

	inline bool testAABBOverlap(const EntityData &a, const EntityData &b)
	{
		if (a.maxZ < b.minZ || a.minZ > b.maxZ)
			return false;
		if (a.maxX < b.minX || a.minX > b.maxX)
			return false;
		if (a.maxY < b.minY || a.minY > b.maxY)
			return false;
		return true;
	}

	void testLargeTargetPairs(
		GameContext &context,
		const std::vector<EntityData> &largeTargets,
		const std::vector<EntityData> &targets,
		float dt
	)
	{
		for (const auto &large : largeTargets)
		{
			for (const auto &tgt : targets)
			{
				if (testAABBOverlap(large, tgt))
					dispatchCollisionPair(context, large, tgt, dt);
			}
		}

		for (std::size_t i = 0; i < largeTargets.size(); ++i)
		{
			for (std::size_t j = i + 1; j < largeTargets.size(); ++j)
			{
				dispatchCollisionPair(context, largeTargets[i], largeTargets[j], dt);
			}
		}
	}

	void testWideProjectileTargets(
		GameContext &context,
		const EntityData &proj,
		const std::vector<EntityData> &targets,
		float dt
	)
	{
		for (const auto &tgt : targets)
		{
			if (testAABBOverlap(proj, tgt))
				dispatchCollisionPair(context, proj, tgt, dt);
		}
	}
}

void systems::DetectEntityCollision::update(GameContext& context, float dt)
{
	thread_local std::vector<EntityData> targets;
	thread_local std::vector<EntityData> largeTargets;
	thread_local std::vector<EntityData> projectiles;
	thread_local SpatialHashGrid grid;

	classifyEntities(context, targets, largeTargets, projectiles);

	grid.reset(targets.size());
	for (std::size_t i = 0; i < targets.size(); ++i)
	{
		grid.insert(static_cast<uint32_t>(i), getCellRange(targets[i]));
	}

	for (std::size_t i = 0; i < targets.size(); ++i)
	{
		const auto &tgtA = targets[i];
		grid.queryFiltered(
			getCellRange(tgtA),
			[i](uint32_t j) { return j > static_cast<uint32_t>(i); },
			[&](uint32_t j) { dispatchCollisionPair(context, tgtA, targets[j], dt); }
		);
	}

	testLargeTargetPairs(context, largeTargets, targets, dt);

	for (const auto &proj : projectiles)
	{
		const float pSpanX = proj.maxX - proj.minX;
		const float pSpanY = proj.maxY - proj.minY;
		const float pSpanZ = proj.maxZ - proj.minZ;
		constexpr float MAX_PROJ_GRID_SPAN = MAX_CELL_SPAN * CELL_SIZE;
		if (pSpanX > MAX_PROJ_GRID_SPAN || pSpanY > MAX_PROJ_GRID_SPAN || pSpanZ > MAX_PROJ_GRID_SPAN)
		{
			testWideProjectileTargets(context, proj, targets, dt);
		}
		else
		{
			grid.queryFiltered(
				getCellRange(proj),
				[](uint32_t) { return true; },
				[&](uint32_t j) { dispatchCollisionPair(context, proj, targets[j], dt); }
			);
		}

		for (const auto &large : largeTargets)
		{
			if (testAABBOverlap(proj, large))
				dispatchCollisionPair(context, proj, large, dt);
		}
	}
}

