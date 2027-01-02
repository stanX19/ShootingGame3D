#ifndef RENDERER_HPP
#define RENDERER_HPP

#include "includes.hpp"
#include "components/physics.hpp"
#include "components/render.hpp"
#include "components/effect.hpp"
#include "components/combat.hpp"
#include "components/spaceship.hpp"
#include "utils.hpp"
#include "game_context.hpp"
#include "frustum.hpp"


class Renderer {
	friend class BenchmarkRenderer;
public:
	explicit Renderer(GameContext &context);
	Renderer(Camera3D&, GameContext &context) : Renderer(context) {}
	~Renderer();
	Renderer(const Renderer &) = delete;
	Renderer &operator=(const Renderer &) = delete;

	void render(float dt, const Camera3D &camera);
	void Render(float dt, const Camera3D &camera) { render(dt, camera); }
	const RenderTexture2D &getSceneTarget() const { return m_sceneTarget; }
	const RenderTexture2D &getBloomTarget() const { return m_bloomTarget; }

private:
	Camera3D m_camera{};
	GameContext &m_context;
	float m_currentDt = 0.0f;
	Shader m_lightedShader{};
	Shader m_skyboxShader{};
	Shader m_defaultShader{};
	Shader m_instancedLightedShader{};
	Shader m_bloomShader{};
	RenderTexture2D m_sceneTarget{};
	RenderTexture2D m_bloomTarget{};

	int m_bloomTexelSizeLoc = 0;
	int m_bloomIntensLoc = 0;
	int m_bloomRadiusLoc = 0;
	int m_isShadedLoc = 0;
	int m_glowIntensityLoc = 0;
	int m_instIsShadedLoc = 0;
	int m_instGlowIntensityLoc = 0;
	
	int m_lightPosLoc = 0;
	int m_lightColorLoc = 0;
	int m_instLightPosLoc = 0;
	int m_instLightColorLoc = 0;
	int m_ambientStrengthLoc = 0;
	int m_normalMapAvailableLoc = 0;
	int m_instancedNormalMapAvailableLoc = 0;
	int m_skyboxHasAlbedoMapLoc = -1;
	int m_skyboxHasEmissionMapLoc = -1;
	int m_skyboxEmissiveColorLoc = -1;
	Frustum m_currentFrustum;

	struct PbrShaderLocs {
		int normalMapAvailable = -1;
		int metalnessMapAvailable = -1;
		int roughnessMapAvailable = -1;
		int aoMapAvailable = -1;
		int pbrEnabled = -1;
		int metalnessValue = -1;
		int roughnessValue = -1;
		int hasEmissionMap = -1;
		int emissiveColor = -1;
		int viewPos = -1;
		int envMap = -1;
		int envMaxMip = -1;
		int hasEnvMap = -1;
		int envInvRotation = -1;
	};
	PbrShaderLocs m_pbrLocs{};
	PbrShaderLocs m_instPbrLocs{};

	struct SkyEnvironment {
		unsigned int textureId = 0;
		float maxMip = 0.0f;
		Matrix invRotation{};
	};

	struct StrechDat {
		float strech;
		Vector3 dir;
	};

	struct ModelInstanceGroup {
		uint64_t key = 0;
		Color color{255, 255, 255, 255};
		bool shaded = false;
		float glowIntensity = 0.0f;
		std::vector<Matrix> transforms;
	};

	struct ModelBatch {
		std::vector<ModelInstanceGroup> groups;
	};

	std::vector<ModelBatch> m_modelBatches;
	std::vector<Matrix> m_tempTransformBuffer;

	void loadDefaultShader();
	void loadShaderWithFallback();
	void setupShaderUniforms();
	void updateFrustum();
	void updateRenderTarget();
	StrechDat getStrech(entt::entity entity) const;
	StrechDat getStrech(entt::entity entity, const physics::Position &pos) const;
	bool isEntityVisible(entt::entity entity, const physics::Position &pos, const render::RenderBody &body, StrechDat &strech) const;
	void drawEntityModel(const physics::Position &pos, const render::RenderBody &body, StrechDat strech = {1.0f, {0,0,0}}, bool isShaded = false, float glowIntensity = 0.0f);
	void drawTrails();
	void drawEntitiesBatched();
	void drawTransparentEntities();
	SkyEnvironment drawEntitiesWithSkyboxShader();
	void drawBoundaryWarning();
	void drawEnergyShield();
	void handleLightSource();
	void bindEnvironmentUniforms(const SkyEnvironment &skyEnv) const;
	void drawDebug();
};

#endif
