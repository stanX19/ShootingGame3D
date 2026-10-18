#ifndef COMPONENTS_RENDER_HPP
#define COMPONENTS_RENDER_HPP

#include "includes.hpp"
#include "model_manager.hpp"

namespace render {

	struct RenderBody {
		t_model_id modelID;
		Color color;
		Vector3 scale;
		Vector3 translation;
		Quaternion rotation;

		RenderBody(t_model_id id, float _scale)
			: modelID(id), color(WHITE), translation({0, 0, 0}), rotation({0, 0, 0, 0}) {
			scale = Vector3{_scale, _scale, _scale};
		}

		RenderBody(t_model_id id, Color color, float _scale, Vector3 _translation = {0.0f, 0.0f, 0.0f}, Quaternion _rotation = {0.0f, 0.0f, 0.0f, 1.0f})
			: modelID(id), color(color), translation(_translation), rotation(_rotation) {
			scale = Vector3{_scale, _scale, _scale};
		}

		RenderBody(
			t_model_id id,
			Color _color = WHITE,
			Vector3 _scale = {1.0f, 1.0f, 1.0f},
			Vector3 _translation = {0.0f, 0.0f, 0.0f},
			Quaternion _rotation = {0.0f, 0.0f, 0.0f, 1.0f}
		)
			: modelID(id), color(_color), scale(_scale), translation(_translation), rotation(_rotation) {}
	};

	struct ModelStrech {
		float scale;
	};

	struct RadiusExpand {
		float speed;
	};

	struct Glowing {
		float intensity = 1.0f;
		Color color = WHITE;
		float distance = 0.08f;
		float falloff = 2.0f;

		Glowing() = default;
		explicit Glowing(float intens) : intensity(intens) {}
		Glowing(Color c, float d = 0.08f, float f = 2.0f)
			: intensity(1.0f), color(c), distance(d), falloff(f) {}
	};

	namespace tag {
		struct LightSource {};
		struct Shaded {};
		struct Glowing {};
		struct SkyBox {};
		struct RotationSyncModel {};
		struct AimDirectionSyncModel {};
		struct VelocitySyncModelRot {};
		struct Transparent {};
	} // namespace tag

} // namespace render

#endif // COMPONENTS_RENDER_HPP
