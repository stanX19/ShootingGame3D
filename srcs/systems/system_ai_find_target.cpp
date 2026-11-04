#include "systems.hpp"
#include "game_context.hpp"
#include "components/faction.hpp"
#include "components/physics.hpp"
#include "components/spaceship.hpp"
#include "components/weapon.hpp"
#include "components/combat.hpp"
#include "components/identity.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <map>
#include <vector>
#include <algorithm>

namespace {
	typedef std::vector<std::tuple<entt::entity, Vector3>> TargetsVector;

	template<typename View>
	TargetsVector searchTargets(View &&targetsIter, faction::FacVal myFaction) {
		TargetsVector ret;

		for (auto [entity, targetFaction, position] : targetsIter) {
			if (targetFaction.value & myFaction)
				continue;
			ret.push_back({entity, position.value});
		}

		return ret;
	}

	std::vector<std::pair<Vector3, float>> collectFriendlyRadars(
		const GameContext &context,
		faction::FacVal myFaction
	) {
		std::vector<std::pair<Vector3, float>> radars;
		auto radarView = context.registry.view<const faction::Faction, const physics::Position, const combat::Radar>();
		for (auto [entity, fac, pos, radar] : radarView.each()) {
			if ((fac.value & myFaction) != 0) {
				radars.push_back({pos.value, radar.distance});
			}
		}
		if (!radars.empty()) {
			return radars;
		}

		auto fallbackView = context.registry.view<const faction::Faction, const physics::Position, const weapon::AimTarget>();
		for (auto [entity, fac, pos, aim] : fallbackView.each()) {
			if ((fac.value & myFaction) != 0) {
				radars.push_back({pos.value, static_cast<float>(context.config.COMBAT_DIST)});
			}
		}
		return radars;
	}

	bool isPositionInRadarRange(
		const Vector3 &pos,
		const std::vector<std::pair<Vector3, float>> &radars
	) {
		for (const auto &[radarPos, radarDist] : radars) {
			if (Vector3Distance(radarPos, pos) <= radarDist) {
				return true;
			}
		}
		return false;
	}

	TargetsVector filterTargetsInRadarRange(
		const TargetsVector &candidates,
		const std::vector<std::pair<Vector3, float>> &radars
	) {
		TargetsVector visible;
		for (const auto &[entity, pos] : candidates) {
			if (isPositionInRadarRange(pos, radars)) {
				visible.push_back({entity, pos});
			}
		}
		return visible;
	}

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

	// angle: cone angle
	// minDist: search distance limit
	entt::entity findClosestTargetInCone(
		const TargetsVector &targets,
		const Vector3 &point,
		const Vector3 &forward,
		float maxAngle,  // 0 to 360 degrees
		float maxDist,  // can be MAXFLOAT
		float angleWeight = 0.7f,
		float distWeight = 0.3f,
		float falloffDist = 50.0f,      // distance falloff for scoring
		const combat::DamageContributors *contributors = nullptr,
		float currentGameTime = 0.0f,
		float threatWeight = 0.0f
	) {
		entt::entity bestTarget = entt::null;
		float bestScore = -1.0f / 0.0f;

		const float cosLimit = cosf(DEG2RAD * maxAngle * 0.5f);

		for (const auto &[entity, pos] : targets) {
			const Vector3 toTarget = pos - point;
			const float dist = Vector3Length(toTarget);
			if (dist > maxDist)
				continue;

			const Vector3 dir = Vector3Normalize(toTarget);
			const float dot = Vector3DotProduct(forward, dir);
			if (dot < cosLimit)
				continue; // outside cone

			// distance factor decays smoothly regardless of maxDist
			const float distFactor = 1.0f / (1.0f + dist / falloffDist);

			float threatBonus = 0.0f;
			if (contributors != nullptr && threatWeight > 0.0f) {
				threatBonus = calculateRetaliationThreat(contributors, entity, currentGameTime);
			}

			// weighted combination
			const float score = angleWeight * dot + distWeight * distFactor + threatWeight * threatBonus;

			if (score > bestScore) {
				bestScore = score;
				bestTarget = entity;
			}
		}

		return bestTarget;
	}

}

void systems::AiFindTarget::update(GameContext &context, [[maybe_unused]] float dt){
	auto targetsView = context.registry.view<const faction::Faction, const physics::Position, combat::tag::Targetable>();
	std::map<faction::FacVal, TargetsVector> allTargetsCache;
	std::map<faction::FacVal, TargetsVector> radarTargetsCache;

	auto moveView = context.registry.view<const faction::Faction, const physics::Position, const physics::Rotation, spaceship::MoveTarget>();
	for (auto [entity, faction, position, rotation, aimTarget] : moveView.each())
	{
		if (allTargetsCache.find(faction.value) == allTargetsCache.end())
			allTargetsCache[faction.value] = searchTargets(targetsView.each(), faction.value);

		const auto *contributors = context.registry.try_get<combat::DamageContributors>(entity);

		aimTarget.entity = findClosestTargetInCone(
			allTargetsCache[faction.value], position.value,
			getForwardVector(rotation.value),
			360.0f, MAXFLOAT, 0.2f, 0.8f, 500.0f,
			contributors, context.gameTime, 1.5f
		);
	}
	
	auto aimView = context.registry.view<const faction::Faction, const physics::Position, const physics::Rotation, weapon::AimTarget,
												weapon::tag::IsWeapon, weapon::tag::AIControlledAim>();
	for (auto [entity, faction, position, rotation, aimTarget] : aimView.each())
	{
		if (allTargetsCache.find(faction.value) == allTargetsCache.end())
			allTargetsCache[faction.value] = searchTargets(targetsView.each(), faction.value);

		if (radarTargetsCache.find(faction.value) == radarTargetsCache.end()) {
			const auto radars = collectFriendlyRadars(context, faction.value);
			radarTargetsCache[faction.value] = filterTargetsInRadarRange(allTargetsCache[faction.value], radars);
		}

		const auto *owner = context.registry.try_get<identity::Owner>(entity);
		const entt::entity parentEntity = (owner != nullptr) ? owner->root : entity;
		const auto *contributors = context.registry.try_get<combat::DamageContributors>(parentEntity);

		aimTarget.entity = findClosestTargetInCone(
			radarTargetsCache[faction.value], position.value,
			getForwardVector(rotation.value),
			90.0f, MAXFLOAT, 0.6f, 0.4f, 200.0f,
			contributors, context.gameTime, 0.8f
		);
	}
}