#ifndef FACTION_MANAGER_HPP
#define FACTION_MANAGER_HPP

#include "components/faction.hpp"
#include "components/combat.hpp"
#include <vector>
#include <unordered_map>
#include <map>

namespace faction {

struct FactionData {
	int score = 0;
	int kills = 0;
	int deaths = 0;
};

class FactionManager {
public:
	FactionManager() = default;
	~FactionManager() = default;

	const std::vector<combat::Perception::TargetEntry>* getTargets(FacVal faction) const;
	void setTargets(FacVal faction, std::vector<combat::Perception::TargetEntry> targets);
	bool hasTargets(FacVal faction) const;
	bool emptyTargets() const;
	void clearTargets();

	FactionData& operator[](FacVal faction);
	const FactionData& operator[](FacVal faction) const;
	FactionData& getFactionData(FacVal faction);
	const FactionData& getFactionData(FacVal faction) const;

	auto begin() noexcept { return m_factionData.begin(); }
	auto end() noexcept { return m_factionData.end(); }
	auto begin() const noexcept { return m_factionData.begin(); }
	auto end() const noexcept { return m_factionData.end(); }

	void clear();

private:
	std::unordered_map<FacVal, std::vector<combat::Perception::TargetEntry>> m_targets;
	std::map<FacVal, FactionData> m_factionData;
};

} // namespace faction

#endif // FACTION_MANAGER_HPP

