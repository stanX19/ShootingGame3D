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
		float falloffDist = 50.0f      // distance falloff for scoring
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

			// weighted combination
			const float score = angleWeight * dot + distWeight * distFactor;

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
	std::map<faction::FacVal, TargetsVector> cache;

	auto moveView = context.registry.view<const faction::Faction, const physics::Position, const physics::Rotation, spaceship::MoveTarget>();
	for (auto [entity, faction, position, rotation, aimTarget] : moveView.each())
	{
		if (cache.find(faction.value) == cache.end())
			cache[faction.value] = searchTargets(targetsView.each(), faction.value);

		aimTarget.entity = findClosestTargetInCone(
			cache[faction.value], position.value,
			getForwardVector(rotation.value),
			360.0f, MAXFLOAT, 0.5f, 0.5f
		);
	}
	
	auto aimView = context.registry.view<const faction::Faction, const physics::Position, const physics::Rotation, weapon::AimTarget,
												weapon::tag::IsWeapon, weapon::tag::AIControlledAim>();
	for (auto [entity, faction, position, rotation, aimTarget] : aimView.each())
	{
		if (cache.find(faction.value) == cache.end())
			cache[faction.value] = searchTargets(targetsView.each(), faction.value);

		aimTarget.entity = findClosestTargetInCone(
			cache[faction.value], position.value,
			getForwardVector(rotation.value),
			90.0f, context.config.COMBAT_DIST
		);
	}
}