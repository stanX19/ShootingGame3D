#include "systems/system_ai_find_target.hpp"
#include "systems/system_target_perception.hpp"
#include "game_context.hpp"
#include "components/faction.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/weapon.hpp"
#include "components/combat.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <vector>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {

float calculateRetaliationThreat(
	const combat::DamageContributors *contributors,
	entt::entity target,
	float currentGameTime
) {
	if (contributors == nullptr || target == entt::null) {
		return 0.0f;
	}

	constexpr float THREAT_WINDOW = 8.0f;
	for (size_t i = 0; i < contributors->count; ++i) {
		const auto &entry = contributors->entries[i];
		if (entry.attacker != target) {
			continue;
		}

		const float age = currentGameTime - entry.lastHitGameTime;
		if (age < 0.0f || age > THREAT_WINDOW) {
			continue;
		}

		const float recency = 1.0f - (age / THREAT_WINDOW);
		const float damageScale = std::min(entry.damage / 100.0f, 1.0f);
		return recency * (0.6f + 0.4f * damageScale);
	}
	return 0.0f;
}

entt::entity findClosestTargetInCone(
	const std::vector<combat::Perception::TargetEntry> &targets,
	const Vector3 &point,
	const Vector3 &forward,
	float maxAngle,
	float maxDist,
	float angleWeight = 0.7f,
	float distWeight = 0.3f,
	float falloffDist = 50.0f,
	const combat::DamageContributors *contributors = nullptr,
	float currentGameTime = 0.0f,
	float threatWeight = 0.0f
) {
	entt::entity bestTarget = entt::null;
	float bestScore = -std::numeric_limits<float>::infinity();
	const float cosLimit = cosf(DEG2RAD * maxAngle * 0.5f);

	for (const auto &[entity, pos] : targets) {
		const Vector3 toTarget = pos - point;
		const float dist = Vector3Length(toTarget);
		if (dist > maxDist) {
			continue;
		}

		const Vector3 dir = Vector3Normalize(toTarget);
		const float dot = Vector3DotProduct(forward, dir);
		if (dot < cosLimit) {
			continue;
		}

		const float distFactor = 1.0f / (1.0f + dist / falloffDist);
		float threatBonus = 0.0f;
		if (contributors != nullptr && threatWeight > 0.0f) {
			threatBonus = calculateRetaliationThreat(contributors, entity, currentGameTime);
		}

		const float score = angleWeight * dot + distWeight * distFactor + threatWeight * threatBonus;
		if (score > bestScore) {
			bestScore = score;
			bestTarget = entity;
		}
	}

	return bestTarget;
}

static void resolveEntityMoveTarget(
	const GameContext &context,
	entt::entity entity,
	const Vector3 &pos,
	const Vector3 &forward,
	spaceship::MoveTarget &moveTarget
) {
	const auto *perception = context.registry.try_get<combat::Perception>(entity);
	if (perception != nullptr) {
		if (perception->visible.empty()) {
			moveTarget.entity = entt::null;
			return;
		}
		const auto *contributors = context.registry.try_get<combat::DamageContributors>(entity);
		moveTarget.entity = findClosestTargetInCone(
			perception->visible, pos, forward,
			360.0f, std::numeric_limits<float>::max(), 0.2f, 0.8f, 500.0f,
			contributors, context.gameTime, 1.5f
		);
		return;
	}

	const auto *fac = context.registry.try_get<faction::Faction>(entity);
	if (fac == nullptr) {
		return;
	}
	const auto *shared = context.factionManager.getTargets(fac->value);
	if (shared == nullptr || shared->empty()) {
		moveTarget.entity = entt::null;
		return;
	}
	if (moveTarget.entity != entt::null && context.registry.valid(moveTarget.entity)) {
		return;
	}
	moveTarget.entity = findClosestTargetInCone(
		*shared, pos, forward, 90.0f, std::numeric_limits<float>::max(), 0.7f, 0.3f, 200.0f
	);
}

} // namespace

void systems::AiFindTarget::update(GameContext &context, [[maybe_unused]] float dt) {
	if (context.factionManager.emptyTargets()) {
		systems::TargetPerception fallbackPerception;
		fallbackPerception.update(context, dt);
	}

	auto moveView = context.registry.view<const physics::Position, const physics::Rotation, spaceship::MoveTarget>();
	for (auto [entity, position, rotation, moveTarget] : moveView.each()) {
		resolveEntityMoveTarget(context, entity, position.value, getForwardVector(rotation.value), moveTarget);
	}

	auto aimView = context.registry.view<const faction::Faction, const physics::Position, const physics::Rotation,
		weapon::AimTarget, weapon::tag::AIControlledAim>();
	for (auto [entity, fac, position, rotation, aimTarget] : aimView.each()) {
		const auto *targets = context.factionManager.getTargets(fac.value);
		if (targets == nullptr || targets->empty()) {
			aimTarget.entity = entt::null;
			continue;
		}

		const auto *contributors = context.registry.try_get<combat::DamageContributors>(entity);
		aimTarget.entity = findClosestTargetInCone(
			*targets, position.value,
			getForwardVector(rotation.value),
			90.0f, std::numeric_limits<float>::max(), 0.6f, 0.4f, 200.0f,
			contributors, context.gameTime, 0.8f
		);
	}
}
