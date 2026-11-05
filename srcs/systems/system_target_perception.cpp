#include "systems/system_target_perception.hpp"
#include "game_context.hpp"
#include "components/faction.hpp"
#include "components/physics.hpp"
#include "components/combat.hpp"
#include "components/spaceship.hpp"
#include "components/weapon.hpp"
#include "raymath.h"
#include <algorithm>
#include <vector>

namespace {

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

	auto fallbackView = context.registry.view<const faction::Faction, const physics::Position>();
	for (auto [entity, fac, pos] : fallbackView.each()) {
		if ((fac.value & myFaction) == 0) {
			continue;
		}
		if (context.registry.any_of<combat::Radar, weapon::AimTarget, spaceship::MoveTarget, combat::Perception>(entity)) {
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
		if (Vector3DistanceSqr(radarPos, pos) <= radarDist * radarDist) {
			return true;
		}
	}
	return false;
}

std::vector<combat::Perception::TargetEntry> collectCandidateTargets(
	const GameContext &context,
	faction::FacVal myFaction
) {
	std::vector<combat::Perception::TargetEntry> candidates;
	auto targetView = context.registry.view<const faction::Faction, const physics::Position, combat::tag::Targetable>();
	for (auto [entity, fac, pos] : targetView.each()) {
		if ((fac.value & myFaction) != 0) {
			continue;
		}
		candidates.push_back(combat::Perception::TargetEntry{entity, pos.value});
	}
	return candidates;
}

std::vector<combat::Perception::TargetEntry> filterSharedTargets(
	const std::vector<combat::Perception::TargetEntry> &candidates,
	const std::vector<std::pair<Vector3, float>> &radars
) {
	std::vector<combat::Perception::TargetEntry> shared;
	for (const auto &cand : candidates) {
		if (isPositionInRadarRange(cand.position, radars)) {
			shared.push_back(cand);
		}
	}
	return shared;
}

bool containsEntry(
	const std::vector<combat::Perception::TargetEntry> &list,
	entt::entity target
) {
	for (const auto &entry : list) {
		if (entry.entity == target) {
			return true;
		}
	}
	return false;
}

void updateEntityPerception(
	combat::Perception &perception,
	const Vector3 &pos,
	float sightRange,
	const std::vector<combat::Perception::TargetEntry> &sharedTargets,
	const std::vector<combat::Perception::TargetEntry> &candidates
) {
	perception.visible.clear();
	perception.visible.reserve(sharedTargets.size() + candidates.size());
	perception.visible.insert(perception.visible.end(), sharedTargets.begin(), sharedTargets.end());

	const float sightRangeSqr = sightRange * sightRange;
	for (const auto &cand : candidates) {
		if (Vector3DistanceSqr(pos, cand.position) > sightRangeSqr) {
			continue;
		}
		if (containsEntry(perception.visible, cand.entity)) {
			continue;
		}
		perception.visible.push_back(cand);
	}
}

} // namespace

const std::vector<combat::Perception::TargetEntry>* systems::TargetPerception::getFactionTargets(
	const GameContext &context,
	faction::FacVal faction
) {
	return context.factionManager.getTargets(faction);
}

void systems::TargetPerception::update(GameContext &context, [[maybe_unused]] float dt) {
	context.factionManager.clearTargets();
	std::map<faction::FacVal, std::vector<combat::Perception::TargetEntry>> candidatesCache;

	auto ensureFactionRadarTargets = [&](faction::FacVal facVal) {
		if (!context.factionManager.hasTargets(facVal)) {
			candidatesCache[facVal] = collectCandidateTargets(context, facVal);
			const auto radars = collectFriendlyRadars(context, facVal);
			context.factionManager.setTargets(facVal, filterSharedTargets(candidatesCache[facVal], radars));
		}
	};

	auto radarView = context.registry.view<const faction::Faction, const combat::Radar>();
	for (auto [entity, fac, radar] : radarView.each()) {
		ensureFactionRadarTargets(fac.value);
	}

	auto observerView = context.registry.view<const faction::Faction, const physics::Position, combat::Perception>();

	for (auto [entity, fac, pos, perception] : observerView.each()) {
		ensureFactionRadarTargets(fac.value);

		const float sightRange = static_cast<float>(context.config.COMBAT_DIST) * 1.5f;
		const auto *shared = context.factionManager.getTargets(fac.value);
		static const std::vector<combat::Perception::TargetEntry> s_emptyTargets{};
		updateEntityPerception(
			perception,
			pos.value,
			sightRange,
			(shared != nullptr) ? *shared : s_emptyTargets,
			candidatesCache[fac.value]
		);
	}
}

