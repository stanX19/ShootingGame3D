#include "events.hpp"
#include "entt_utils.hpp"
#include "components/combat.hpp"
#include "components/score.hpp"
#include "components/identity.hpp"
#include "components/sound.hpp"
#include "components/physics.hpp"
#include "components/collision.hpp"
#include "components/weapon.hpp"
#include "components/faction.hpp"
#include <iostream>

namespace {
	void tryEmitDeathSound(const event::KillEvent& evt) {
		auto soundPtr = evt.context->registry.try_get<sound::DeathSound>(evt.victim.id);
		if (!soundPtr || soundPtr->id == sound::NONE) return;

		evt.context->dispatcher.enqueue<event::SoundEvent>(event::SoundEvent{
			evt.context,
			soundPtr->id,
			evt.victim.pos,
			soundPtr->volume
		});
	}

	void addScore(GameContext &context, entt::entity entity, int score) {
		auto [scorePtr, ownerPtr] = context.registry.try_get<score::Score, identity::Owner>(entity);
		if (scorePtr)
			scorePtr->value += score;
		if (ownerPtr && ownerPtr->root != entity && context.registry.valid(ownerPtr->root))
			addScore(context, ownerPtr->root, score);
	}

	void handleFactionDataUpdate(const event::KillEvent& evt) {
		if (!evt.context->registry.all_of<identity::tag::Spaceship>(evt.victim.id))
			return;
		auto &factionManager = evt.context->factionManager;
		auto killerFacPtr = evt.context->registry.try_get<faction::Faction>(evt.killer.id);
		auto victimFacPtr = evt.context->registry.try_get<faction::Faction>(evt.victim.id);
		auto victimScorePtr = evt.context->registry.try_get<score::KilledScore>(evt.victim.id);

		if (killerFacPtr) {
			auto &killerData = factionManager[killerFacPtr->value];
			killerData.kills += 1;
			killerData.score += victimScorePtr ? victimScorePtr->value : 0;
		}
		if (victimFacPtr) {
			auto &victimData = factionManager[victimFacPtr->value];
			victimData.deaths += 1;
		}
	}

	void handleScoreTransfer(const event::KillEvent& evt) {
		auto victimScorePtr = evt.context->registry.try_get<score::KilledScore>(evt.victim.id);
		if (victimScorePtr)
			addScore(*evt.context, evt.killer.id, victimScorePtr->value);
	}


	void fixVictimPosition(const event::KillEvent& evt) {
		auto victimPosPtr = evt.context->registry.try_get<physics::Position>(evt.victim.id);
		if (victimPosPtr) {
			victimPosPtr->value = evt.victim.pos;
		}
	}

	// need a better name for the function below
	void handleVictimPhysics(const event::KillEvent& evt) {
		fixVictimPosition(evt);
	}

	entt::entity resolveEffectiveKiller(const event::KillEvent& evt) {
		const entt::entity directKiller = evt.killer.id;
		const auto *killerOwner = evt.context->registry.try_get<identity::Owner>(directKiller);
		const entt::entity rootKiller = killerOwner ? killerOwner->root : directKiller;

		const bool isInvalidKiller = (rootKiller == entt::null || !evt.context->registry.valid(rootKiller));
		const bool isSuicide = (rootKiller == evt.victim.id);
		const bool isAsteroid = (directKiller != entt::null &&
		                         evt.context->registry.valid(directKiller) &&
		                         evt.context->registry.any_of<identity::tag::Asteroid>(directKiller));
		if (!isInvalidKiller && !isSuicide && !isAsteroid)
			return rootKiller;

		const auto *contributors = evt.context->registry.try_get<combat::DamageContributors>(evt.victim.id);
		if (!contributors)
			return rootKiller;

		const float maxAge = evt.context ? evt.context->config.killAttr.fallbackAttributionWindowSeconds : 10.0f;
		const entt::entity fallback = contributors->getLastDamageDealer(evt.context->gameTime, maxAge, evt.victim.id);
		if (fallback != entt::null && evt.context->registry.valid(fallback))
			return fallback;

		return rootKiller;
	}

	bool tryHandlePlayerDeathToast(const event::KillEvent& evt, entt::entity effectiveKiller) {
		if (evt.context->currentPlayer == entt::null || evt.victim.id != evt.context->currentPlayer)
			return false;

		const std::string killerName = evt.context->match.getEntityDisplayName(evt.context->registry, effectiveKiller, "");
		const std::string message = (!killerName.empty())
			? ("Killed by " + killerName)
			: "You have been killed";
		evt.context->hudManager.addToastLeftLog(message, RED);
		return true;
	}

	bool isEligibleForAssist(
		const combat::DamageContributors::DamageContributorEntry &entry,
		float maxHp,
		float totalDamage,
		float gameTime,
		const GameConfig::KillAttr &config
	) {
		if ((gameTime - entry.lastHitGameTime) > config.assistWindowSeconds)
			return false;
		if (totalDamage <= 0.0f || entry.damage < config.assistThresholdPct * totalDamage)
			return false;
		if (maxHp > 0.0f && entry.damage < config.assistThresholdPct * maxHp)
			return false;
		return true;
	}

	void tryHandleKillAssistToast(const event::KillEvent& evt, entt::entity effectiveKiller, const std::string &victimName) {
		if (evt.context->currentPlayer == entt::null)
			return;
		const auto *contributors = evt.context->registry.try_get<combat::DamageContributors>(evt.victim.id);
		if (!contributors)
			return;

		const combat::HP *hpPtr = evt.context->registry.try_get<combat::HP>(evt.victim.id);
		const float maxHp = hpPtr ? hpPtr->maxValue : 0.0f;
		const float totalDamage = contributors->getTotalDamage();

		for (size_t i = 0; i < contributors->count; ++i) {
			const auto &entry = contributors->entries[i];
			if (entry.attacker != evt.context->currentPlayer || entry.attacker == effectiveKiller)
				continue;
			if (!isEligibleForAssist(entry, maxHp, totalDamage, evt.context->gameTime, evt.context->config.killAttr))
				continue;

			evt.context->hudManager.addToastLeftLog("Kill assist " + victimName, SKYBLUE);
			return;
		}
	}

	void recordPilotKillAndAssists(const event::KillEvent& evt, entt::entity effectiveKiller) {
		if (!evt.context || !evt.context->registry.all_of<identity::tag::Spaceship>(evt.victim.id))
			return;
		match::Pilot *victimPilot = evt.context->match.findPilotByEntity(evt.context->registry, evt.victim.id);
		if (victimPilot == nullptr)
			return;
		victimPilot->deaths += 1;

		match::Pilot *killerPilot = evt.context->match.findPilotByEntity(evt.context->registry, effectiveKiller);
		if (killerPilot != nullptr && killerPilot != victimPilot && killerPilot->faction != victimPilot->faction)
			killerPilot->kills += 1;

		const auto [contributors, hpPtr] =
			evt.context->registry.try_get<const combat::DamageContributors, const combat::HP>(evt.victim.id);
		if (contributors == nullptr)
			return;
		const float maxHp = (hpPtr != nullptr) ? hpPtr->maxValue : 0.0f;
		const float totalDamage = contributors->getTotalDamage();
		for (size_t i = 0; i < contributors->count; ++i) {
			const auto &entry = contributors->entries[i];
			if (entry.attacker == effectiveKiller)
				continue;
			if (!isEligibleForAssist(entry, maxHp, totalDamage, evt.context->gameTime, evt.context->config.killAttr))
				continue;
			match::Pilot *assistPilot = evt.context->match.findPilotByEntity(evt.context->registry, entry.attacker);
			if (assistPilot != nullptr && assistPilot != killerPilot && assistPilot->faction != victimPilot->faction)
				assistPilot->assists += 1;
		}
	}

	void handleKillToast(const event::KillEvent& evt, entt::entity effectiveKiller) {
		if (!evt.context)
			return;

		if (tryHandlePlayerDeathToast(evt, effectiveKiller))
			return;

		if (!evt.context->registry.all_of<identity::tag::Spaceship>(evt.victim.id))
			return;

		const std::string victimName = evt.context->match.getEntityDisplayName(evt.context->registry, evt.victim.id, "Enemy");

		if (evt.context->currentPlayer != entt::null && effectiveKiller == evt.context->currentPlayer) {
			evt.context->hudManager.addToastLeftLog("Killed " + victimName, SKYBLUE);
			return;
		}

		tryHandleKillAssistToast(evt, effectiveKiller, victimName);
	}
}

void event::Listener::handleKillEvent(const event::KillEvent& evt) {
	tryEmitDeathSound(evt);
	const entt::entity effectiveKiller = resolveEffectiveKiller(evt);
	handleFactionDataUpdate(evt);
	recordPilotKillAndAssists(evt, effectiveKiller);
	handleScoreTransfer(evt);
	handleVictimPhysics(evt);
	handleKillToast(evt, effectiveKiller);
}