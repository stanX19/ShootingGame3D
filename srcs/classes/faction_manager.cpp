#include "classes/faction_manager.hpp"

const std::vector<combat::Perception::TargetEntry>* faction::FactionManager::getTargets(FacVal faction) const {
	const auto it = m_targets.find(faction);
	if (it == m_targets.end()) {
		return nullptr;
	}
	return &it->second;
}

void faction::FactionManager::setTargets(FacVal faction, std::vector<combat::Perception::TargetEntry> targets) {
	m_targets[faction] = std::move(targets);
}

bool faction::FactionManager::hasTargets(FacVal faction) const {
	return m_targets.find(faction) != m_targets.end();
}

bool faction::FactionManager::emptyTargets() const {
	return m_targets.empty();
}

void faction::FactionManager::clearTargets() {
	m_targets.clear();
}

faction::FactionData& faction::FactionManager::operator[](FacVal faction) {
	return m_factionData[faction];
}

const faction::FactionData& faction::FactionManager::operator[](FacVal faction) const {
	static const FactionData s_defaultData{};
	const auto it = m_factionData.find(faction);
	if (it == m_factionData.end()) {
		return s_defaultData;
	}
	return it->second;
}

faction::FactionData& faction::FactionManager::getFactionData(FacVal faction) {
	return m_factionData[faction];
}

const faction::FactionData& faction::FactionManager::getFactionData(FacVal faction) const {
	return (*this)[faction];
}

void faction::FactionManager::clear() {
	m_targets.clear();
	m_factionData.clear();
}

