#include "systems/system_player_respawn.hpp"
#include "systems/system_unit_spawn.hpp"
#include "game_context.hpp"
#include "entities.hpp"
#include "game_utils.hpp"
#include "components/physics.hpp"
#include "components/identity.hpp"
#include "components/spaceship.hpp"
#include "components/weapon.hpp"
#include "components/faction.hpp"
#include "components/camera.hpp"
#include "components/combat.hpp"
#include "components/warp.hpp"
#include "utils/vector_rotation_utils.hpp"

namespace {

void setupPlayerControlledUnit(GameContext &context, entt::entity unit) {
	if (context.registry.all_of<spaceship::AIMoveControl>(unit)) {
		context.registry.remove<spaceship::AIMoveControl>(unit);
	}
	if (context.registry.all_of<weapon::tag::AIControlledFire>(unit)) {
		context.registry.remove<weapon::tag::AIControlledFire>(unit);
	}
	context.registry.emplace_or_replace<weapon::AimTarget>(unit);
	context.registry.emplace_or_replace<weapon::tag::AIControlledAim>(unit);
	context.registry.emplace_or_replace<weapon::tag::PlayerControlledFire>(unit);
	context.registry.emplace_or_replace<camera::UnitCamera>(unit);
	context.registry.emplace_or_replace<combat::Perception>(unit);
	context.currentPlayer = unit;
}

} // namespace

void systems::PlayerRespawn::update(GameContext &context, float dt) {
	if (context.registry.valid(context.currentPlayer)) {
		if (m_redeployToast.isValid()) {
			context.hudManager.dismissToast(m_redeployToast);
			m_redeployToast.reset();
		}
		m_deathTimer = 0.0f;
		return;
	}

	const float respawnDelay = context.config.getFloat("game.playerRespawnDelay", 1.5f);
	const float remaining = std::max(0.0f, respawnDelay - m_deathTimer);
	const std::string redeployMsg = TextFormat("Redeploying in %.1fs...", remaining);

	if (!m_redeployToast.isValid()) {
		ToastConfig config;
		config.text = redeployMsg;
		config.slot = ToastSlot::CENTER;
		config.fontSize = 32;
		config.color = YELLOW;
		config.duration = 0.0f;
		config.priority = ToastPriority::HIGH;
		m_redeployToast = context.hudManager.addToast(config);
	} else {
		context.hudManager.updateToastText(m_redeployToast, redeployMsg);
	}

	m_deathTimer += dt;
	if (m_deathTimer < respawnDelay) {
		return;
	}

	m_deathTimer = 0.0f;
	if (m_redeployToast.isValid()) {
		context.hudManager.dismissToast(m_redeployToast);
		m_redeployToast.reset();
	}
	const faction::Faction playerFaction{faction::FAC_BLUE};
	const Vector3 stagingPos = game_utils::getFactionStagingPoint(context, playerFaction);

	entt::entity playerUnit = entt::null;
	if (context.config.settings.spawnRandomUnitOnRespawn) {
		playerUnit = spawnRandomUnit(context, stagingPos, playerFaction);
		setupPlayerControlledUnit(context, playerUnit);
	} else {
		playerUnit = spawnPlayer(context, stagingPos);
	}
	const geometry::BBox stagingBounds = systems::UnitSpawn::getFactionStagingBounds(context.config.arena, playerFaction);
	const geometry::BBox destBounds = systems::UnitSpawn::getFactionSpawnBounds(context.config.arena, playerFaction);
	context.registry.emplace<warp::WarpStaging>(playerUnit, warp::WarpStaging{stagingBounds, destBounds, 20.0f});

	const Vector3 destCenter = destBounds.getCenter();
	const Vector3 toDest = destCenter - stagingPos;
	const Vector3 aimDir = (Vector3LengthSqr(toDest) > 1e-4f) ? Vector3Normalize(toDest) : context.config.arena.battleAxis;
	context.registry.emplace_or_replace<physics::Rotation>(playerUnit, vector3ToRotation(aimDir));
}