#include "classes/battle_match.hpp"
#include "classes/game_config.hpp"
#include "components/identity.hpp"
#include "components/spaceship.hpp"
#include "components/weapon.hpp"
#include "components/camera.hpp"
#include "components/combat.hpp"
#include <algorithm>
#include <array>
#include <numeric>
#include <random>

namespace {

constexpr std::array<const char *, 60> BOT_HANDLES = {
	"iamobama", "segs", "furina", "freedom", "wifi",
	"WhiffKhalifa", "LeBronzeJames", "CtrlAltDefeat", "CarryPotter", "Trolldemort",
	"PaidActor", "Plastic1", "Iron4", "RushB", "WKeyOnly",
	"AltF4", "VACBanned", "RandomCrit", "Pootis", "NoAudio",
	"Ping999", "LagSpike", "Error404", "AutoBalance", "TouchGrass",
	"Uninstalled", "MomSaidPause", "MonitorOff", "LegallyBlind", "CerealKiller",
	"YourMom", "WindowsUpdate", "LoadingScreen", "UnpaidIntern", "WetSocks",
	"Glockamole", "ChrisPBacon", "SirLagsAlot", "ieatsoap", "Cardboard1",
	"AFK", "Reconnecting", "TaxEvader", "NoobMaster69", "LeeroyJenkins",
	"Gigachad", "Skibidi", "SussyBaka", "Gojo", "Goku",
	"Faker", "Shrek", "Sans", "Kirby", "Miku",
	"HuTao", "Raiden", "Vergil", "MasterChief", "WalterWhite"
};

constexpr std::array<const char *, 8> BOT_PREFIXES = {
	"xX_", "pro_", "lil_", "ez_", "not_", "real_", "mr_", "dr_"
};

std::array<std::size_t, BOT_HANDLES.size()> makeShuffledHandleOrder() {
	std::array<std::size_t, BOT_HANDLES.size()> order{};
	std::iota(order.begin(), order.end(), 0);
	std::mt19937 rng(std::random_device{}());
	std::shuffle(order.begin(), order.end(), rng);
	return order;
}

std::string nextBotHandle(const std::array<std::size_t, BOT_HANDLES.size()> &order, std::size_t &cursor) {
	const std::size_t idx = cursor++;
	if (idx < order.size()) {
		return std::string(BOT_HANDLES[order[idx]]);
	}
	const std::size_t extra = idx - order.size();
	const char *prefix = BOT_PREFIXES[extra % BOT_PREFIXES.size()];
	const char *root = BOT_HANDLES[order[extra % order.size()]];
	const std::size_t num = (extra / order.size()) + 1;
	return std::string(prefix) + root + std::to_string(num);
}

std::vector<faction::FacVal> discoverRosterFactions(const GameConfig &config) {
	std::vector<faction::FacVal> factions;
	for (const auto &arena : config.arenas) {
		if (arena.type != config::Arena::Type::PEACE || arena.faction == faction::FAC_NONE) {
			continue;
		}
		if (std::find(factions.begin(), factions.end(), arena.faction) == factions.end()) {
			factions.push_back(arena.faction);
		}
	}
	if (factions.empty()) {
		factions.push_back(faction::FAC_BLUE);
		factions.push_back(faction::FAC_RED);
	}
	return factions;
}

void clearShipFireRequests(entt::registry &registry, entt::entity ship) {
	registry.remove<weapon::tag::FireRequest>(ship);
	const auto view = registry.view<const weapon::WeaponParent, weapon::tag::FireRequest>();
	std::vector<entt::entity> toClear;
	for (const auto [weaponEntity, parent] : view.each()) {
		if (parent.parent == ship) {
			toClear.push_back(weaponEntity);
		}
	}
	for (const entt::entity weaponEntity : toClear) {
		registry.remove<weapon::tag::FireRequest>(weaponEntity);
	}
}

std::optional<std::size_t> findOrInsertFactionSlot(
	std::array<faction::FacVal, 16> &seen,
	std::size_t &count,
	faction::FacVal fac
) {
	for (std::size_t i = 0; i < count; ++i) {
		if (seen[i] == fac)
			return i;
	}
	if (count >= seen.size())
		return std::nullopt;
	seen[count] = fac;
	return count++;
}

} // namespace

const char *match::factionLabel(faction::FacVal faction) {
	if (faction == faction::FAC_BLUE)
		return "BLUE";
	if (faction == faction::FAC_RED)
		return "RED";
	return "FACTION";
}

void match::applyShipControlMode(entt::registry &registry, entt::entity ship, match::ControlMode mode) {
	if (!registry.valid(ship)) {
		return;
	}
	clearShipFireRequests(registry, ship);
	(void)registry.get_or_emplace<weapon::AimTarget>(ship);
	registry.emplace_or_replace<weapon::tag::AIControlledAim>(ship);
	(void)registry.get_or_emplace<combat::Perception>(ship);

	if (mode == match::ControlMode::HUMAN) {
		registry.remove<spaceship::AIMoveControl>(ship);
		registry.remove<spaceship::MoveTarget>(ship);
		registry.remove<weapon::tag::AIControlledFire>(ship);
		registry.emplace_or_replace<spaceship::tag::PlayerControlledMove>(ship);
		registry.emplace_or_replace<weapon::tag::PlayerControlledFire>(ship);
		(void)registry.get_or_emplace<camera::UnitCamera>(ship);
		return;
	}

	registry.remove<spaceship::tag::PlayerControlledMove>(ship);
	registry.remove<weapon::tag::PlayerControlledFire>(ship);
	(void)registry.get_or_emplace<spaceship::MoveTarget>(ship);
	registry.emplace_or_replace<spaceship::AIMoveControl>(ship, spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);
	registry.emplace_or_replace<weapon::tag::AIControlledFire>(ship);
}

void match::BattleMatch::reset() {
	m_pilots.clear();
	m_nextId = 1;
	m_localHumanPilotId = match::INVALID_PILOT_ID;
	phase = match::Phase::PRE_MATCH;
	winnerFaction = faction::FAC_NONE;
	endTime = 0.0f;
	spectateTarget = entt::null;
}

void match::BattleMatch::evaluateElimination(const entt::registry &registry, float gameTime) {
	if (phase != match::Phase::IN_PROGRESS) {
		return;
	}
	std::array<faction::FacVal, 16> seen{};
	std::array<bool, 16> surviving{};
	std::size_t factionCount = 0;
	for (const auto &p : m_pilots) {
		if (p.faction == faction::FAC_NONE) {
			continue;
		}
		const std::optional<std::size_t> idx = findOrInsertFactionSlot(seen, factionCount, p.faction);
		if (idx.has_value() && (p.reservesRemaining > 0 || registry.valid(p.ship))) {
			surviving[*idx] = true;
		}
	}
	if (factionCount < 2) {
		return;
	}
	std::size_t survivingCount = 0;
	faction::FacVal lastSurvivor = faction::FAC_NONE;
	for (std::size_t i = 0; i < factionCount; ++i) {
		if (!surviving[i]) {
			continue;
		}
		survivingCount++;
		lastSurvivor = seen[i];
	}
	if (survivingCount > 1) {
		return;
	}
	phase = match::Phase::ENDED;
	endTime = gameTime;
	winnerFaction = (survivingCount == 1) ? lastSurvivor : faction::FAC_NONE;
}

match::Outcome match::BattleMatch::getOutcomeForFaction(faction::FacVal faction) const {
	if (phase != match::Phase::ENDED)
		return match::Outcome::NONE;
	if (winnerFaction == faction::FAC_NONE)
		return match::Outcome::DRAW;
	return (winnerFaction == faction) ? match::Outcome::VICTORY : match::Outcome::DEFEAT;
}

void match::BattleMatch::initFleetRoster(const GameConfig &config) {
	initFleetRoster(config, std::max(0, config.shipsPerPilot - 1));
}

void match::BattleMatch::initFleetRoster(const GameConfig &config, int reservesPerPilot) {
	reset();
	const int pilotsPerFaction = std::max(1, config.UNIT_COUNT);
	const int reserves = std::max(0, reservesPerPilot);
	const std::vector<faction::FacVal> factions = discoverRosterFactions(config);
	const std::array<std::size_t, BOT_HANDLES.size()> handleOrder = makeShuffledHandleOrder();
	std::size_t handleCursor = 0;

	for (std::size_t facIdx = 0; facIdx < factions.size(); ++facIdx) {
		const faction::FacVal fac = factions[facIdx];
		for (int slot = 0; slot < pilotsPerFaction; ++slot) {
			const bool isHuman = (facIdx == 0 && slot == 0);
			const std::string callsign = isHuman ? "You" : nextBotHandle(handleOrder, handleCursor);
			const match::ControlMode mode = isHuman ? match::ControlMode::HUMAN : match::ControlMode::AI;
			const match::PilotId pid = addPilot(callsign, fac, mode, reserves);
			m_localHumanPilotId = isHuman ? pid : m_localHumanPilotId;
		}
	}
}

match::PilotId match::BattleMatch::addPilot(
	const std::string &name,
	faction::FacVal faction,
	match::ControlMode mode,
	int reserves
) {
	match::Pilot entry;
	entry.id = m_nextId++;
	entry.name = name;
	entry.faction = faction;
	entry.controlMode = mode;
	entry.reservesRemaining = std::max(0, reserves);
	m_pilots.push_back(entry);
	return entry.id;
}

void match::BattleMatch::setLocalHumanPilotId(match::PilotId id) {
	m_localHumanPilotId = id;
}

match::PilotId match::BattleMatch::getLocalHumanPilotId() const {
	return m_localHumanPilotId;
}

std::optional<std::size_t> match::BattleMatch::findPilotIndex(match::PilotId id) const {
	for (std::size_t i = 0; i < m_pilots.size(); ++i) {
		if (m_pilots[i].id == id) {
			return i;
		}
	}
	return std::nullopt;
}

std::optional<std::size_t> match::BattleMatch::findPilotIndexByEntity(
	const entt::registry &registry,
	entt::entity entity
) const {
	if (entity == entt::null || !registry.valid(entity)) {
		return std::nullopt;
	}
	const auto *pilotIdPtr = registry.try_get<const identity::PilotId>(entity);
	if (pilotIdPtr == nullptr) {
		return std::nullopt;
	}
	return findPilotIndex(pilotIdPtr->value);
}

match::Pilot *match::BattleMatch::findPilot(match::PilotId id) {
	const std::optional<std::size_t> idx = findPilotIndex(id);
	return idx.has_value() ? &m_pilots[*idx] : nullptr;
}

const match::Pilot *match::BattleMatch::findPilot(match::PilotId id) const {
	const std::optional<std::size_t> idx = findPilotIndex(id);
	return idx.has_value() ? &m_pilots[*idx] : nullptr;
}

match::Pilot *match::BattleMatch::findLocalHumanPilot() {
	return findPilot(m_localHumanPilotId);
}

const match::Pilot *match::BattleMatch::findLocalHumanPilot() const {
	return findPilot(m_localHumanPilotId);
}

match::Pilot *match::BattleMatch::findPilotByEntity(const entt::registry &registry, entt::entity entity) {
	const std::optional<std::size_t> idx = findPilotIndexByEntity(registry, entity);
	return idx.has_value() ? &m_pilots[*idx] : nullptr;
}

const match::Pilot *match::BattleMatch::findPilotByEntity(const entt::registry &registry, entt::entity entity) const {
	const std::optional<std::size_t> idx = findPilotIndexByEntity(registry, entity);
	return idx.has_value() ? &m_pilots[*idx] : nullptr;
}

bool match::BattleMatch::setPilotControlMode(entt::registry &registry, match::PilotId id, match::ControlMode mode) {
	match::Pilot *p = findPilot(id);
	if (p == nullptr) {
		return false;
	}
	p->controlMode = mode;
	if (registry.valid(p->ship)) {
		match::applyShipControlMode(registry, p->ship, mode);
	}
	return true;
}

std::string match::BattleMatch::getEntityDisplayName(
	const entt::registry &registry,
	entt::entity entity,
	const std::string &fallback
) const {
	if (entity == entt::null || !registry.valid(entity)) {
		return fallback;
	}
	const match::Pilot *p = findPilotByEntity(registry, entity);
	if (p != nullptr && !p->name.empty()) {
		return p->name;
	}
	const auto *namePtr = registry.try_get<const identity::Name>(entity);
	return (namePtr != nullptr && !namePtr->value.empty()) ? namePtr->value : fallback;
}

std::vector<faction::FacVal> match::BattleMatch::getParticipatingFactions() const {
	std::vector<faction::FacVal> factions;
	for (const auto &p : m_pilots) {
		if (p.faction == faction::FAC_NONE) {
			continue;
		}
		if (std::find(factions.begin(), factions.end(), p.faction) == factions.end()) {
			factions.push_back(p.faction);
		}
	}
	return factions;
}

match::FactionFleetStatus match::BattleMatch::getFactionFleetStatus(
	const entt::registry &registry,
	faction::FacVal faction
) const {
	match::FactionFleetStatus status;
	for (const auto &p : m_pilots) {
		if (p.faction != faction) {
			continue;
		}
		status.pilotCount += 1;
		status.totalReserves += std::max(0, p.reservesRemaining);
		if (registry.valid(p.ship)) {
			status.activeShips += 1;
		}
	}
	return status;
}
