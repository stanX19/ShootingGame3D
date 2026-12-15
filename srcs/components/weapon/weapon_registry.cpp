#include "classes/weapon_registry.hpp"
#include "weapons.hpp"
#include "basic_utils.hpp"
#include "components/render.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>

void weapon::WeaponRegistry::init(const GameConfig &globalCfg)
{
	registerPredefinedFunctions();
	parseAllWeapons(globalCfg);
}

void weapon::WeaponRegistry::registerPredefinedFunctions()
{
	m_predefinedFunctions["basic"] = emplaceWeaponBasic;
	m_predefinedFunctions["sniper"] = emplaceWeaponSniper;
	m_predefinedFunctions["burstSniper"] = emplaceWeaponBurstSniper;
	m_predefinedFunctions["machineGun"] = emplaceWeaponMachineGun;
	m_predefinedFunctions["shotgun"] = emplaceWeaponShotgun;
	m_predefinedFunctions["bigBall"] = emplaceWeaponBigBall;

	m_predefinedFunctions["lazerBasic"] = emplaceWeaponLazerBasic;
	m_predefinedFunctions["lazerMachineGun"] = emplaceWeaponLazerMachineGun;
	m_predefinedFunctions["deletor"] = emplaceWeaponLazerDeletor;
	m_predefinedFunctions["lazerShotgun"] = emplaceWeaponLazerShotgun;

	m_predefinedFunctions["missileBasic"] = emplaceWeaponMissileBasic;
	m_predefinedFunctions["swarm"] = emplaceWeaponMissileSwarm;
	m_predefinedFunctions["torpedo"] = emplaceWeaponMissileTorpedo;
	m_predefinedFunctions["nuke"] = emplaceWeaponMissileNuke;
	m_predefinedFunctions["missileSniper"] = emplaceWeaponMissileSniper;
	m_predefinedFunctions["flares"] = emplaceWeaponMissileFlares;
}

nlohmann::json weapon::WeaponRegistry::resolveDefinition(
	const std::string &id,
	const nlohmann::json &templates,
	const nlohmann::json &weapons,
	std::unordered_set<std::string> &visited,
	int depth,
	const std::string &defaultTemplate
) const {
	if (depth > 8 || !visited.insert(id).second) {
		return nlohmann::json::object();
	}

	nlohmann::json raw = nlohmann::json::object();
	if (templates.is_object() && templates.contains(id)) {
		raw = templates[id];
	} else if (weapons.is_object() && weapons.contains(id)) {
		raw = weapons[id];
	} else {
		return nlohmann::json::object();
	}

	nlohmann::json merged = raw;
	if (raw.contains("template") && raw["template"].is_string()) {
		const std::string parentId = raw["template"].get<std::string>();
		nlohmann::json parentResolved = resolveDefinition(parentId, templates, weapons, visited, depth + 1, defaultTemplate);
		parentResolved.update(merged);
		merged = parentResolved;
	} else if (!defaultTemplate.empty() && id != defaultTemplate) {
		nlohmann::json baseResolved = resolveDefinition(defaultTemplate, templates, weapons, visited, depth + 1, defaultTemplate);
		baseResolved.update(merged);
		merged = baseResolved;
	}

	return merged;
}

void weapon::WeaponRegistry::parseAllWeapons(const GameConfig &globalCfg)
{
	const nlohmann::json weaponsSection = globalCfg.getSection("weapons.weapons");
	const nlohmann::json templatesSection = globalCfg.getSection("weapons.templates");
	const std::string defaultTemplate = globalCfg.getString("weapons.defaultTemplate", "");
	if (weaponsSection.is_null() || !weaponsSection.is_object())
		return;

	for (const auto &[key, value] : weaponsSection.items())
	{
		(void)value;
		std::unordered_set<std::string> visited;
		const nlohmann::json resolved = resolveDefinition(key, templatesSection, weaponsSection, visited, 0, defaultTemplate);

		const std::string templateType = resolved.value("template", defaultTemplate);
		const std::string name = resolved.value("name", key);
		const bool isSpecial = resolved.value("isSpecial", false);
		const std::string category = resolved.value("category", isSpecial ? "special" : "light");

		WeaponData data{
			key,
			name,
			templateType,
			category,
			isSpecial,
			[resolved](GameContext &context, entt::entity entity, const GameConfig &) {
				emplaceConfiguredWeapon(context, entity, resolved);
			},
			resolved
		};

		m_allWeapons[key] = data;
	}
}

std::vector<std::string> weapon::WeaponRegistry::getWeaponIdsByType(const std::string &type) const
{
	std::vector<std::string> ids;
	for (const auto &[id, data] : m_allWeapons)
	{
		if (data.type == type)
		{
			ids.push_back(id);
		}
	}
	return ids;
}

std::vector<std::string> weapon::WeaponRegistry::getWeaponIdsByCategory(const std::string &category) const
{
	std::vector<std::string> ids;
	for (const auto &[id, data] : m_allWeapons)
	{
		if (data.category == category)
		{
			ids.push_back(id);
		}
	}
	return ids;
}

std::vector<std::string> weapon::WeaponRegistry::getCategories() const
{
	std::vector<std::string> categories;
	for (const auto &[id, data] : m_allWeapons)
	{
		if (std::find(categories.begin(), categories.end(), data.category) == categories.end())
		{
			categories.push_back(data.category);
		}
	}
	return categories;
}

bool weapon::WeaponRegistry::isMountCompatible(const std::string &mountCategory, const std::string &weaponId) const
{
	const auto *data = getWeaponData(weaponId);
	if (data == nullptr)
		return false;

	return mountCategory == data->category;
}

std::vector<std::string> weapon::WeaponRegistry::getCompatibleWeaponIds(const std::string &mountCategory) const
{
	std::vector<std::string> ids;
	for (const auto &[id, data] : m_allWeapons)
	{
		if (isMountCompatible(mountCategory, id))
		{
			ids.push_back(id);
		}
	}
	return ids;
}

std::string weapon::WeaponRegistry::getDefaultWeaponIdForMount(const std::string &mountCategory) const
{
	const auto options = getCompatibleWeaponIds(mountCategory);
	if (options.empty())
	{
		throw std::invalid_argument("WEAPON: no compatible weapons configured for mount category '" + mountCategory + "'");
	}
	return options.front();
}

std::string weapon::WeaponRegistry::getRandomWeaponIdForMount(const std::string &mountCategory, int value) const
{
	const auto compatible = getCompatibleWeaponIds(mountCategory);
	if (compatible.empty())
		return {};

	const long long nonNegative = value < 0
		? -static_cast<long long>(value)
		: static_cast<long long>(value);
	const std::size_t index = static_cast<std::size_t>(nonNegative) % compatible.size();
	return compatible[index];
}

bool weapon::WeaponRegistry::hasWeapon(const std::string &id) const
{
	return m_allWeapons.find(id) != m_allWeapons.end()
		|| m_predefinedFunctions.find(id) != m_predefinedFunctions.end();
}

const weapon::WeaponData* weapon::WeaponRegistry::getWeaponData(const std::string &id) const
{
	const auto it = m_allWeapons.find(id);
	return (it != m_allWeapons.end()) ? &it->second : nullptr;
}

void weapon::WeaponRegistry::emplaceWeaponById(GameContext &context, entt::entity entity, const std::string &id) const
{
	const auto it = m_allWeapons.find(id);
	if (it == m_allWeapons.end()) {
		const auto predIt = m_predefinedFunctions.find(id);
		if (predIt != m_predefinedFunctions.end()) {
			predIt->second(context, entity, context.config);
		}
		return;
	}

	it->second.emplaceFunc(context, entity, context.config);

	const std::string turretRef = it->second.resolvedJson.value("turretRef", "");
	if (turretRef.empty() || !context.registry.all_of<render::tag::AimDirectionSyncModel>(entity))
		return;

	const std::string defaultModel = context.config.getString("turrets.default", "assets/Models/turrets/basic_shooter/turret_basic_shooter.obj");
	const std::string modelPath = context.config.getString("turrets.turrets." + turretRef + ".modelPath", defaultModel);
	auto *renderBody = context.registry.try_get<render::RenderBody>(entity);
	if (renderBody != nullptr) {
		renderBody->modelID = context.modelManager.loadModel(modelPath);
	}
}
