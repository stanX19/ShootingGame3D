#include "classes/hud_manager.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/collision.hpp"
#include "components/combat.hpp"
#include "components/spaceship.hpp"
#include "components/identity.hpp"
#include "utils/algorithm_utils.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>

namespace {
	constexpr size_t MAX_DAMAGE_NUMBERS = 64;
	constexpr size_t MAX_LEFT_LOG_ENTRIES = 5;
	constexpr float FLOAT_SPEED = 3.5f;

	Vector3 computeTargetOffset(const entt::registry &registry, entt::entity target, Vector3 hitPos) {
		if (target == entt::null || !registry.valid(target) || !registry.all_of<physics::Position>(target))
			return Vector3Zeros;
		const Vector3 targetPos = registry.get<physics::Position>(target).value;
		return Vector3Subtract(hitPos, targetPos);
	}

	void updateDamageNumberPosition(HudManager::ActiveDamageNumber &dmg, float dt, const entt::registry &registry) {
		dmg.timer += dt;
		dmg.offset.y += FLOAT_SPEED * dt;
		dmg.scale = std::max(1.0f, dmg.scale - 3.0f * dt);

		if (dmg.target != entt::null && registry.valid(dmg.target) && registry.all_of<physics::Position>(dmg.target)) {
			const Vector3 targetPos = registry.get<physics::Position>(dmg.target).value;
			dmg.worldPos = Vector3Add(targetPos, dmg.offset);
			return;
		}
		dmg.worldPos.y += FLOAT_SPEED * dt;
	}
}

HudManager::HudManager() {
	m_damageRequests.reserve(32);
	m_toastRequests.reserve(16);
	m_damageNumbers.reserve(MAX_DAMAGE_NUMBERS);
	m_toasts.reserve(16);
}

void HudManager::setObservedEntity(entt::entity entity) {
	m_observedEntity = entity;
}

entt::entity HudManager::getObservedEntity() const {
	return m_observedEntity;
}

void HudManager::reportDamage(entt::entity attacker, entt::entity target, float amount, Vector3 hitPos, HitType hitType) {
	reportDamage(attacker, target, amount, hitPos, Vector3Zeros, hitType);
}

void HudManager::reportDamage(entt::entity attacker, entt::entity target, float amount, Vector3 hitPos, Vector3 targetOffset, HitType hitType) {
	m_damageRequests.push_back({attacker, target, amount, hitPos, targetOffset, hitType});
}

void HudManager::reportImpact(entt::entity target, float damage, bool isEnergy) {
	reportImpact(target, damage, Vector3{0.0f, 0.0f, 1.0f}, isEnergy);
}

void HudManager::reportImpact(entt::entity target, float damage, Vector3 impactDir, bool isEnergy) {
	if (damage <= 0.0f)
		return;
	if (m_observedEntity == entt::null || target != m_observedEntity)
		return;

	if (Vector3LengthSqr(impactDir) < 0.001f) {
		impactDir = Vector3{0.0f, 0.0f, 1.0f};
	} else {
		impactDir = Vector3Normalize(impactDir);
	}

	float mag = 0.0f;
	float dur = 0.0f;
	float freq = 0.0f;

	if (isEnergy) {
		mag = std::clamp(damage * 0.0015f, 0.03f, 0.06f);
		dur = 0.08f;
		freq = 30.0f;
	} else if (damage < 35.0f) {
		mag = std::clamp(damage * 0.005f, 0.05f, 0.14f);
		dur = 0.15f;
		freq = 20.0f;
	} else if (damage < 90.0f) {
		mag = std::clamp(damage * 0.004f, 0.14f, 0.32f);
		dur = 0.22f;
		freq = 16.0f;
	} else {
		mag = std::clamp(damage * 0.0035f, 0.32f, 0.60f);
		dur = std::clamp(damage * 0.0025f, 0.25f, 0.45f);
		freq = 11.0f;
	}

	// 1. Directional Coalescing: combine rapid hits from similar directions (~35 deg cone)
	for (auto &existing : m_activeShakes) {
		if (Vector3DotProduct(existing.direction, impactDir) > 0.8f) {
			existing.timer = 0.0f;
			existing.magnitude = std::min(existing.magnitude + mag * 0.5f, 1.00f);
			existing.duration = std::max(existing.duration, dur);
			existing.frequency = freq;
			return;
		}
	}

	// 2. Add new shake if slots available
	if (m_activeShakes.size() < MAX_ACTIVE_SHAKES) {
		m_activeShakes.push_back(ActiveShake{impactDir, mag, dur, 0.0f, freq});
		return;
	}

	// 3. Energy-Based Eviction: evict the shake with lowest remaining energy
	float lowestEnergy = 1e9f;
	size_t lowestIdx = 0;
	for (size_t i = 0; i < m_activeShakes.size(); ++i) {
		const float progress = m_activeShakes[i].timer / m_activeShakes[i].duration;
		const float env = (progress < 1.0f) ? (1.0f - progress) : 0.0f;
		const float energy = m_activeShakes[i].magnitude * (env * env);
		if (energy < lowestEnergy) {
			lowestEnergy = energy;
			lowestIdx = i;
		}
	}

	if (mag > lowestEnergy) {
		m_activeShakes[lowestIdx] = ActiveShake{impactDir, mag, dur, 0.0f, freq};
	}
}

ToastHandle HudManager::addToast(const ToastConfig &config) {
	static uint32_t s_nextToastId = 1;
	ToastConfig cfg = config;
	if (cfg.id == 0) {
		cfg.id = s_nextToastId++;
	}
	m_toastRequests.push_back(cfg);
	return ToastHandle{cfg.id};
}

void HudManager::updateToastText(ToastHandle handle, const std::string &newText) {
	if (!handle.isValid())
		return;
	for (auto &req : m_toastRequests) {
		if (req.id == handle.id) {
			req.text = newText;
		}
	}
	for (auto &t : m_toasts) {
		if (t.id == handle.id) {
			t.text = newText;
			return;
		}
	}
}

void HudManager::dismissToast(ToastHandle handle) {
	if (!handle.isValid())
		return;
	std::erase_if(m_toastRequests, [id = handle.id](const ToastConfig &req) {
		return req.id == id;
	});
	std::erase_if(m_toasts, [id = handle.id](const ActiveToast &t) {
		return t.id == id;
	});
}

void HudManager::addToastLeftLog(const std::string &message, Color color) {
	ToastConfig config;
	config.text = message;
	config.color = color;
	config.fontSize = 18;
	config.duration = 4.0f;
	config.slot = ToastSlot::LEFT_LOG;
	config.priority = ToastPriority::NORMAL;
	m_toastRequests.push_back(config);
}

void HudManager::addToastTopNotif(const std::string &message, ToastPriority priority, Color color) {
	ToastConfig config;
	config.text = message;
	config.color = color;
	config.fontSize = 26;
	config.duration = 3.0f;
	config.slot = ToastSlot::TOP_NOTIF;
	config.priority = priority;
	m_toastRequests.push_back(config);
}

void HudManager::assignFirstFreeSlot(const std::string &text) {
	for (auto &slot : m_warningSlots) {
		if (slot.text.empty()) {
			slot.text = text;
			return;
		}
	}
}

void HudManager::rebuildWarningToasts(const std::vector<WarningAlert> &alerts) {
	std::erase_if(m_toasts, [](const ActiveToast &t) {
		return t.slot >= ToastSlot::WARNING_TOP;
	});
	for (const auto &slot : m_warningSlots) {
		if (slot.text.empty())
			continue;
		for (const auto &alert : alerts) {
			if (alert.text != slot.text)
				continue;
			ActiveToast newToast;
			newToast.text = alert.text;
			newToast.color = ColorAlpha(RED, alert.alpha);
			newToast.timer = 0.0f;
			newToast.maxDuration = 0.0f;
			newToast.priority = ToastPriority::CRITICAL;
			newToast.slot = slot.slot;
			m_toasts.push_back(std::move(newToast));
			break;
		}
	}
}

void HudManager::setWarningAlerts(const std::vector<WarningAlert> &alerts) {
	for (auto &slot : m_warningSlots) {
		if (slot.text.empty())
			continue;
		const bool active = std::any_of(alerts.begin(), alerts.end(), [&](const auto &a) {
			return a.text == slot.text;
		});
		if (!active)
			slot.text.clear();
	}
	for (const auto &alert : alerts) {
		const bool assigned = std::any_of(std::begin(m_warningSlots), std::end(m_warningSlots), [&](const auto &s) {
			return s.text == alert.text;
		});
		if (!assigned)
			assignFirstFreeSlot(alert.text);
	}
	rebuildWarningToasts(alerts);
}

void HudManager::clearWarningToasts() {
	std::erase_if(m_toasts, [](const ActiveToast &t) {
		return t.slot >= ToastSlot::WARNING_TOP;
	});
	for (auto &slot : m_warningSlots) {
		slot.text.clear();
	}
}

void HudManager::reset() {
	m_damageRequests.clear();
	m_toastRequests.clear();
	m_damageNumbers.clear();
	m_toasts.clear();
	m_observedEntity = entt::null;
	clearWarnings();
	clearWarningToasts();
	m_activeShakes.clear();
	m_shakeOffset = Vector3Zeros;
	m_renderingCamera = Camera3D{};
}

size_t HudManager::getActiveDamageNumberCount() const {
	return m_damageNumbers.size();
}

size_t HudManager::getActiveToastCount() const {
	return m_toasts.size();
}

void HudManager::processDamageRequests(GameContext &context) {
	for (const auto &req : m_damageRequests) {
		if (m_observedEntity != entt::null && req.attacker != m_observedEntity)
			continue;

		bool aggregated = false;
		for (auto &existing : m_damageNumbers) {
			if (existing.target == entt::null || existing.target != req.target)
				continue;
			if (existing.timer >= context.config.hud.damageNumbers.resetCooldown)
				continue;

			existing.totalDamage += req.amount;
			existing.timer = 0.0f;
			existing.scale = std::min(existing.scale + 0.05f, 1.25f);
			existing.worldPos = req.hitPos;
			existing.offset = (Vector3LengthSqr(req.targetOffset) > 0.0f)
				? req.targetOffset
				: computeTargetOffset(context.registry, req.target, req.hitPos);

			if (req.hitType == HitType::KILL) {
				existing.hitType = HitType::KILL;
			} else if (req.hitType == HitType::CRITICAL && existing.hitType == HitType::NORMAL) {
				existing.hitType = HitType::CRITICAL;
			}

			aggregated = true;
			break;
		}

		if (aggregated)
			continue;

		// Remove previous damage numbers for this target so old text disappears
		// immediately instead of slowly fading away when the moving target gets a new text
		if (req.target != entt::null) {
			std::erase_if(m_damageNumbers, [target = req.target](const auto &d) {
				return d.target == target;
			});
		}

		if (m_damageNumbers.size() >= MAX_DAMAGE_NUMBERS)
			m_damageNumbers.erase(m_damageNumbers.begin());

		ActiveDamageNumber newDmg;
		newDmg.target = req.target;
		newDmg.worldPos = req.hitPos;
		newDmg.offset = (Vector3LengthSqr(req.targetOffset) > 0.0f)
			? req.targetOffset
			: computeTargetOffset(context.registry, req.target, req.hitPos);
		newDmg.totalDamage = req.amount;
		newDmg.timer = 0.0f;
		newDmg.maxDuration = 1.0f;
		newDmg.scale = 1.15f;
		newDmg.hitType = req.hitType;
		m_damageNumbers.push_back(newDmg);
	}
	m_damageRequests.clear();
}

void HudManager::processToastRequests() {
	for (const auto &req : m_toastRequests) {
		if (req.slot == ToastSlot::LEFT_LOG) {
			size_t logCount = 0;
			for (const auto &t : m_toasts) {
				if (t.slot == ToastSlot::LEFT_LOG)
					logCount++;
			}
			if (logCount >= MAX_LEFT_LOG_ENTRIES) {
				for (auto it = m_toasts.begin(); it != m_toasts.end(); ++it) {
					if (it->slot == ToastSlot::LEFT_LOG) {
						m_toasts.erase(it);
						break;
					}
				}
			}
		} else if (req.slot == ToastSlot::TOP_NOTIF) {
			for (auto it = m_toasts.begin(); it != m_toasts.end();) {
				if (it->slot == ToastSlot::TOP_NOTIF && it->priority <= req.priority) {
					it = m_toasts.erase(it);
				} else {
					++it;
				}
			}
		}

		ActiveToast newToast;
		newToast.id = req.id;
		newToast.text = req.text;
		newToast.screenPos = req.screenPos;
		newToast.fontSize = req.fontSize;
		newToast.color = req.color;
		newToast.timer = 0.0f;
		newToast.maxDuration = req.duration;
		newToast.priority = req.priority;
		newToast.slot = req.slot;
		m_toasts.push_back(newToast);
	}
	m_toastRequests.clear();
}

void HudManager::updateActiveDamageNumbers(float dt, GameContext &context) {
	for (auto it = m_damageNumbers.begin(); it != m_damageNumbers.end();) {
		updateDamageNumberPosition(*it, dt, context.registry);
		if (it->timer >= it->maxDuration) {
			it = m_damageNumbers.erase(it);
			continue;
		}
		++it;
	}
}

void HudManager::updateActiveToasts(float dt) {
	for (auto it = m_toasts.begin(); it != m_toasts.end();) {
		if (it->maxDuration <= 0.0f) {
			++it;
			continue;
		}
		it->timer += dt;
		if (it->timer >= it->maxDuration) {
			it = m_toasts.erase(it);
			continue;
		}
		++it;
	}
}

void HudManager::updateScreenShake(float dt, GameContext &context) {
	m_renderingCamera = context.mainCamera;

	const float shakeScale = context.config.settings.screenShakeMagnitude;
	if (shakeScale <= 0.001f || m_activeShakes.empty()) {
		m_activeShakes.clear();
		m_shakeOffset = Vector3Zeros;
		return;
	}

	Vector3 camForward = Vector3Subtract(context.mainCamera.target, context.mainCamera.position);
	if (Vector3LengthSqr(camForward) < 0.001f) {
		camForward = Vector3{0.0f, 0.0f, 1.0f};
	} else {
		camForward = Vector3Normalize(camForward);
	}
	Vector3 camUp = context.mainCamera.up;
	if (Vector3LengthSqr(camUp) < 0.001f) {
		camUp = Vector3{0.0f, 1.0f, 0.0f};
	} else {
		camUp = Vector3Normalize(camUp);
	}

	Vector3 totalOffset = Vector3Zeros;

	for (auto it = m_activeShakes.begin(); it != m_activeShakes.end();) {
		it->timer += dt;
		if (it->timer >= it->duration) {
			it = m_activeShakes.erase(it);
			continue;
		}

		const float progress = it->timer / it->duration;
		const float envelope = (1.0f - progress) * (1.0f - progress);
		const float wave = std::cos(it->timer * it->frequency * 2.0f * PI);
		const float disp = it->magnitude * envelope * wave;

		Vector3 effectiveDir = it->direction;
		const float dF = Vector3DotProduct(it->direction, camForward);
		// Only kinetic impacts (frequency < 25.0f) induce mechanical pitch recoil
		if (std::abs(dF) > 0.05f && it->frequency < 25.0f) {
			const Vector3 pitchRecoil = Vector3Scale(camUp, -dF * 0.35f);
			effectiveDir = Vector3Add(effectiveDir, pitchRecoil);
		}

		totalOffset = Vector3Add(totalOffset, Vector3Scale(effectiveDir, disp));
		++it;
	}

	constexpr float MAX_BASE_OFFSET = 1.2f;
	const float len = Vector3Length(totalOffset);
	if (len > MAX_BASE_OFFSET) {
		totalOffset = Vector3Scale(totalOffset, MAX_BASE_OFFSET / len);
	}
	totalOffset = Vector3Scale(totalOffset, shakeScale);

	m_shakeOffset = totalOffset;
	m_renderingCamera.target = Vector3Add(m_renderingCamera.target, m_shakeOffset);
	m_renderingCamera.position = Vector3Add(m_renderingCamera.position, Vector3Scale(m_shakeOffset, 0.18f));
}

void HudManager::update(float dt, GameContext &context) {
	processDamageRequests(context);
	processToastRequests();
	updateActiveDamageNumbers(dt, context);
	updateActiveToasts(dt);
	updateScreenShake(dt, context);
}
