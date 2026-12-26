#pragma once

#include "includes.hpp"
#include "components/faction.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class GameConfig;

namespace match {

	// Match-scoped participant handle (distinct from any future persistent account UID).
	typedef uint32_t PilotId;
	constexpr PilotId INVALID_PILOT_ID = 0;
	constexpr int DEFAULT_RESERVES_PER_PILOT = 3;

	enum class ControlMode : uint8_t {
		HUMAN = 0,
		AI
	};

	enum class Phase : uint8_t {
		PRE_MATCH = 0,
		IN_PROGRESS,
		ENDED
	};

	enum class Outcome : uint8_t {
		NONE = 0,
		VICTORY,
		DEFEAT,
		DRAW
	};

	struct Pilot {
		PilotId id = INVALID_PILOT_ID;
		std::string name;
		faction::FacVal faction = faction::FAC_NONE;
		ControlMode controlMode = ControlMode::AI;
		entt::entity ship = entt::null;
		int reservesRemaining = 0;
		float respawnTimer = 0.0f;
		int kills = 0;
		int deaths = 0;
		int assists = 0;
		float damageDealt = 0.0f;
	};

	struct FactionFleetStatus {
		int pilotCount = 0;
		int activeShips = 0;
		int totalReserves = 0;

		bool isEliminated() const {
			return pilotCount > 0 && activeShips <= 0 && totalReserves <= 0;
		}
	};

	void applyShipControlMode(entt::registry &registry, entt::entity ship, ControlMode mode);
	const char *factionLabel(faction::FacVal faction);

	class BattleMatch {
	public:
		Phase phase = Phase::PRE_MATCH;
		faction::FacVal winnerFaction = faction::FAC_NONE;
		float endTime = 0.0f;
		entt::entity spectateTarget = entt::null;

		bool isOver() const { return phase == Phase::ENDED; }
		void start() { phase = Phase::IN_PROGRESS; }
		void reset();
		void evaluateElimination(const entt::registry &registry, float gameTime);
		Outcome getOutcomeForFaction(faction::FacVal faction) const;

		void initFleetRoster(const GameConfig &config, int reservesPerPilot = DEFAULT_RESERVES_PER_PILOT);
		PilotId addPilot(const std::string &name, faction::FacVal faction, ControlMode mode, int reserves);

		void setLocalHumanPilotId(PilotId id);
		PilotId getLocalHumanPilotId() const;

		Pilot *findPilot(PilotId id);
		const Pilot *findPilot(PilotId id) const;
		Pilot *findLocalHumanPilot();
		const Pilot *findLocalHumanPilot() const;
		Pilot *findPilotByEntity(const entt::registry &registry, entt::entity entity);
		const Pilot *findPilotByEntity(const entt::registry &registry, entt::entity entity) const;

		bool setPilotControlMode(entt::registry &registry, PilotId id, ControlMode mode);
		std::string getEntityDisplayName(const entt::registry &registry, entt::entity entity, const std::string &fallback) const;
		std::vector<faction::FacVal> getParticipatingFactions() const;
		FactionFleetStatus getFactionFleetStatus(const entt::registry &registry, faction::FacVal faction) const;

		std::vector<Pilot> &getPilots() { return m_pilots; }
		const std::vector<Pilot> &getPilots() const { return m_pilots; }
		bool empty() const { return m_pilots.empty(); }

	private:
		std::optional<std::size_t> findPilotIndex(PilotId id) const;
		std::optional<std::size_t> findPilotIndexByEntity(const entt::registry &registry, entt::entity entity) const;

		std::vector<Pilot> m_pilots;
		PilotId m_nextId = 1;
		PilotId m_localHumanPilotId = INVALID_PILOT_ID;
	};

} // namespace match
