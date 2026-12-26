#pragma once

#include "includes.hpp"
#include <vector>
#include <string>
#include <utility>

class GameContext;
class GameConfig;

enum class HitType {
	NORMAL = 0,
	CRITICAL,
	KILL
};

inline Color hitTypeToColor(HitType type) {
	if (type == HitType::KILL)
		return RED;
	if (type == HitType::CRITICAL)
		return ORANGE;
	return WHITE;
}

enum class ToastPriority {
	LOW = 0,
	NORMAL,
	HIGH,
	CRITICAL
};

struct ToastHandle {
	uint32_t id = 0;
	bool isValid() const { return id != 0; }
	void reset() { id = 0; }
};

enum class ToastSlot {
	FREEFORM = 0,
	LEFT_LOG,
	TOP_NOTIF,
	CENTER,
	WARNING_TOP,
	WARNING_LEFT,
	WARNING_RIGHT
};

struct ToastConfig {
	uint32_t id = 0;
	std::string text;
	Vector2 screenPos{0.0f, 0.0f};
	int fontSize = 20;
	Color color = WHITE;
	float duration = 3.0f;
	ToastPriority priority = ToastPriority::NORMAL;
	ToastSlot slot = ToastSlot::FREEFORM;
};

struct DamageReport {
	entt::entity attacker = entt::null;
	entt::entity target = entt::null;
	float amount = 0.0f;
	Vector3 hitPos{0.0f, 0.0f, 0.0f};
	Vector3 targetOffset{0.0f, 0.0f, 0.0f};
	HitType hitType = HitType::NORMAL;
};

class HudManager {
public:
	HudManager();
	~HudManager() = default;

	void setObservedEntity(entt::entity entity);
	entt::entity getObservedEntity() const;

	void reportDamage(entt::entity attacker, entt::entity target, float amount, Vector3 hitPos, HitType hitType = HitType::NORMAL);
	void reportDamage(entt::entity attacker, entt::entity target, float amount, Vector3 hitPos, Vector3 targetOffset, HitType hitType = HitType::NORMAL);
	void reportImpact(entt::entity target, float damage, bool isEnergy = false);
	void reportImpact(entt::entity target, float damage, Vector3 impactDir, bool isEnergy = false);
	ToastHandle addToast(const ToastConfig &config);
	bool updateToastText(ToastHandle handle, const std::string &newText);
	void dismissToast(ToastHandle handle);
	void addToastLeftLog(const std::string &message, Color color = WHITE);
	void addToastTopNotif(const std::string &message, ToastPriority priority = ToastPriority::HIGH, Color color = YELLOW);
	struct WarningAlert {
		std::string text;
		float alpha = 1.0f;
	};
	void setWarningAlerts(const std::vector<WarningAlert> &alerts);
	void clearWarningToasts();

	void update(float dt, GameContext &context);
	void reset();

	size_t getActiveDamageNumberCount() const;
	size_t getActiveToastCount() const;
	size_t getActiveShakeCount() const { return m_activeShakes.size(); }
	Vector3 getScreenShakeOffset() const { return m_shakeOffset; }
	const Camera3D& getRenderingCamera() const { return m_renderingCamera; }

	struct ActiveShake {
		Vector3 direction{0.0f, 0.0f, 0.0f};
		float magnitude = 0.0f;
		float duration = 0.2f;
		float timer = 0.0f;
		float frequency = 25.0f;
	};

	struct ActiveDamageNumber {
		entt::entity target = entt::null;
		Vector3 worldPos{0.0f, 0.0f, 0.0f};
		Vector3 offset{0.0f, 0.0f, 0.0f};
		float totalDamage = 0.0f;
		float timer = 0.0f;
		float maxDuration = 1.0f;
		float scale = 1.0f;
		HitType hitType = HitType::NORMAL;
	};

	struct ActiveToast {
		uint32_t id = 0;
		std::string text;
		Vector2 screenPos{0.0f, 0.0f};
		int fontSize = 20;
		Color color = WHITE;
		float timer = 0.0f;
		float maxDuration = 3.0f;
		ToastPriority priority = ToastPriority::NORMAL;
		ToastSlot slot = ToastSlot::FREEFORM;
	};

	const std::vector<ActiveDamageNumber>& getActiveDamageNumbers() const { return m_damageNumbers; }
	const std::vector<ActiveToast>& getActiveToasts() const { return m_toasts; }
	const std::vector<ActiveShake>& getActiveShakes() const { return m_activeShakes; }

	bool hasCollisionWarnings() const { return !m_collisionWarnings.empty(); }
	float getCollisionAlertAlpha() const { return m_collisionAlpha; }
	const std::vector<std::pair<Vector3, float>>& getCollisionWarnings() const { return m_collisionWarnings; }

	bool hasMissileWarnings() const { return !m_missileWarnings.empty(); }
	float getMissileAlertAlpha() const { return m_missileAlpha; }
	const std::vector<std::pair<Vector3, float>>& getMissileWarnings() const { return m_missileWarnings; }

	void setCollisionWarnings(std::vector<std::pair<Vector3, float>> warnings, float alpha) {
		m_collisionWarnings = std::move(warnings);
		m_collisionAlpha = alpha;
	}

	void setMissileWarnings(std::vector<std::pair<Vector3, float>> warnings, float alpha) {
		m_missileWarnings = std::move(warnings);
		m_missileAlpha = alpha;
	}

	void clearWarnings() {
		m_collisionWarnings.clear();
		m_collisionAlpha = 0.0f;
		m_missileWarnings.clear();
		m_missileAlpha = 0.0f;
		clearWarningToasts();
	}

private:
	entt::entity m_observedEntity = entt::null;
	std::vector<DamageReport> m_damageRequests;
	std::vector<ToastConfig> m_toastRequests;
	std::vector<ActiveDamageNumber> m_damageNumbers;
	std::vector<ActiveToast> m_toasts;

	struct WarningSlot {
		std::string text;
		ToastSlot slot = ToastSlot::FREEFORM;
	};
	WarningSlot m_warningSlots[3] = {
		{"", ToastSlot::WARNING_TOP},
		{"", ToastSlot::WARNING_LEFT},
		{"", ToastSlot::WARNING_RIGHT}
	};
	void assignFirstFreeSlot(const std::string &text);
	void rebuildWarningToasts(const std::vector<WarningAlert> &alerts);

	float m_collisionAlpha = 0.0f;
	std::vector<std::pair<Vector3, float>> m_collisionWarnings;

	float m_missileAlpha = 0.0f;
	std::vector<std::pair<Vector3, float>> m_missileWarnings;

	void processDamageRequests(GameContext &context);
	void processToastRequests();
	void updateActiveDamageNumbers(float dt, GameContext &context);
	void updateActiveToasts(float dt);
	void updateScreenShake(float dt, GameContext &context);

	static constexpr size_t MAX_ACTIVE_SHAKES = 8;
	std::vector<ActiveShake> m_activeShakes;
	Vector3 m_shakeOffset = Vector3Zeros;
	Camera3D m_renderingCamera{};
};
