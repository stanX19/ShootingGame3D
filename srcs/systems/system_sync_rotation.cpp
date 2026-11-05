#include "systems/system_sync_rotation.hpp"
#include "game_context.hpp"
#include "components/physics.hpp"
#include "components/render.hpp"
#include "components/weapon.hpp"
#include "utils/vector_rotation_utils.hpp"

namespace {
	void rotationSyncModel(GameContext &context, [[maybe_unused]] float dt) {
		auto view = context.registry.view<const physics::Rotation, render::RenderBody, render::tag::RotationSyncModel>();
		for (auto entity : view) {
			const physics::Rotation& rotation = view.get<const physics::Rotation>(entity);
			render::RenderBody& body = view.get<render::RenderBody>(entity);
			body.rotation = rotation.value;
		}
	}

	void aimDirectionSyncModel(GameContext &context, [[maybe_unused]] float dt) {
		auto viewAimOnly = context.registry.view<const weapon::AimDirection, render::RenderBody, render::tag::AimDirectionSyncModel>(entt::exclude<physics::Rotation>);
		for (auto entity : viewAimOnly) {
			const weapon::AimDirection& aim = viewAimOnly.get<const weapon::AimDirection>(entity);
			render::RenderBody& body = viewAimOnly.get<render::RenderBody>(entity);
			body.rotation = vector3ToRotation(aim.value);
		}

		auto viewAimAndRot = context.registry.view<const weapon::AimDirection, const physics::Rotation, render::RenderBody, render::tag::AimDirectionSyncModel>();
		for (auto entity : viewAimAndRot) {
			const weapon::AimDirection& aim = viewAimAndRot.get<const weapon::AimDirection>(entity);
			const physics::Rotation& rotation = viewAimAndRot.get<const physics::Rotation>(entity);
			render::RenderBody& body = viewAimAndRot.get<render::RenderBody>(entity);
			body.rotation = vector3ToRotation(aim.value, rotation.value);
		}
	}

	void velocitySyncModelRot(GameContext &context, [[maybe_unused]] float dt) {
		for (auto [entity, vel, body] : context.registry.view<const physics::Velocity, render::RenderBody, render::tag::VelocitySyncModelRot>().each()) {
			body.rotation = vector3ToRotation(vel.value);
		}
	}

	void velocitySyncRot(GameContext &context, [[maybe_unused]] float dt) {
		for (auto [entity, vel, rot] : context.registry.view<const physics::Velocity, physics::Rotation, physics::tag::VelocitySyncRot>().each()) {
			rot.value = vector3ToRotation(vel.value);
		}
	}
}

void systems::SyncModelRotation::update(GameContext &context, [[maybe_unused]] float dt) {
	rotationSyncModel(context, dt);
	aimDirectionSyncModel(context, dt);
	velocitySyncModelRot(context, dt);
	velocitySyncRot(context, dt);
}

