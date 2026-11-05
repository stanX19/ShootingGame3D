#include "classes/faction_manager.hpp"

namespace faction {

const std::vector<combat::Perception::TargetEntry>* FactionManager::getTargets(FacVal faction) const {
	auto it = m_targets.find(faction);
	if (it == m_targets.end()) {
		return nullptr;
	}
	return &it->second;
}

void FactionManager::setTargets(FacVal faction, std::vector<combat::Perception::TargetEntry> targets) {
	m_targets[faction] = std::move(targets);
}

bool FactionManager::hasTargets(FacVal faction) const {
	return m_targets.find(faction) != m_targets.end();
}

bool FactionManager::emptyTargets() const {
	return m_targets.empty();
}

void FactionManager::clearTargets() {
	m_targets.clear();
}

FactionData& FactionManager::operator[](FacVal faction) {
	return m_factionData[faction];
}

const FactionData& FactionManager::operator[](FacVal faction) const {
	static const FactionData s_defaultData{};
	auto it = m_factionData.find(faction);
	if (it == m_factionData.end()) {
		return s_defaultData;
	}
	return it->second;
}

FactionData& FactionManager::getFactionData(FacVal faction) {
	return m_factionData[faction];
}

const FactionData& FactionManager::getFactionData(FacVal faction) const {
	return (*this)[faction];
}

void FactionManager::clear() {
	m_targets.clear();
	m_factionData.clear();
}

} // namespace faction

