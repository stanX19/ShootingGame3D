#include "renderer.hpp"
#include "draw_utils.hpp"
#include "components/faction.hpp"
#include "rlgl.h"
#include <iostream>
#include <algorithm>

Renderer::Renderer(GameContext &context)
	: m_context(context)
{
	loadDefaultShader();
	loadShaderWithFallback();
	setupShaderUniforms();
}

Renderer::~Renderer()
{
	if (!IsWindowReady())
		return;

	if (m_lightedShader.id > 0 && m_lightedShader.id != rlGetShaderIdDefault())
	{
		UnloadShader(m_lightedShader);
		m_lightedShader = {0, nullptr};
	}

	if (m_skyboxShader.id > 0 && m_skyboxShader.id != rlGetShaderIdDefault())
	{
		UnloadShader(m_skyboxShader);
		m_skyboxShader = {0, nullptr};
	}

	if (m_defaultShader.id > 0 && m_defaultShader.id != rlGetShaderIdDefault())
	{
		UnloadShader(m_defaultShader);
		m_defaultShader = {0, nullptr};
	}


	if (m_instancedLightedShader.id > 0 && m_instancedLightedShader.id != rlGetShaderIdDefault())
	{
		UnloadShader(m_instancedLightedShader);
		m_instancedLightedShader = {0, nullptr};
	}

	if (m_bloomShader.id > 0 && m_bloomShader.id != rlGetShaderIdDefault())
	{
		UnloadShader(m_bloomShader);
		m_bloomShader = {0, nullptr};
	}

	if (m_sceneTarget.id > 0)
	{
		UnloadRenderTexture(m_sceneTarget);
		m_sceneTarget = RenderTexture2D{};
	}

	if (m_bloomTarget.id > 0)
	{
		UnloadRenderTexture(m_bloomTarget);
		m_bloomTarget = RenderTexture2D{};
	}
}

void Renderer::loadDefaultShader()
{
	m_defaultShader = LoadShader(NULL, NULL);
}

void Renderer::loadShaderWithFallback()
{
	m_lightedShader = LoadShader("shaders/sunlight.vs", "shaders/sunlight.fs");
	if (m_lightedShader.id == 0)
	{
		TraceLog(LOG_WARNING, "Custom shader failed to load. Using default shader.");
		m_lightedShader = LoadShader(NULL, NULL);
	}

	m_skyboxShader = LoadShader("shaders/skybox.vs", "shaders/skybox.fs");
	if (m_skyboxShader.id == 0)
	{
		TraceLog(LOG_WARNING, "Custom shader failed to load. Using default shader.");
		m_skyboxShader = LoadShader(NULL, NULL);
	}


	m_instancedLightedShader = LoadShader("shaders/instanced_sunlight.vs", "shaders/sunlight.fs");
	if (m_instancedLightedShader.id == 0)
	{
		TraceLog(LOG_WARNING, "Instanced lighted shader failed to load. Using lighted shader.");
		m_instancedLightedShader = m_lightedShader;
	}
	else
	{
		m_instancedLightedShader.locs[SHADER_LOC_MATRIX_MVP] = GetShaderLocation(m_instancedLightedShader, "mvp");
		m_instancedLightedShader.locs[SHADER_LOC_VERTEX_INSTANCE_TX] = GetShaderLocationAttrib(m_instancedLightedShader, "instanceTransform");
	}

	m_bloomShader = LoadShader(NULL, "shaders/bloom.fs");
	if (m_bloomShader.id == 0)
	{
		TraceLog(LOG_WARNING, "Bloom shader failed to load. Using default shader.");
		m_bloomShader = LoadShader(NULL, NULL);
	}
}

static void initPbrShaderLocs(Shader &shader, int normalMapAvailableLoc, auto &locs)
{
	if (shader.locs != nullptr)
	{
		shader.locs[SHADER_LOC_MAP_ROUGHNESS] = GetShaderLocation(shader, "roughnessMap");
		shader.locs[SHADER_LOC_MAP_OCCLUSION] = GetShaderLocation(shader, "aoMap");
		shader.locs[SHADER_LOC_MAP_EMISSION] = GetShaderLocation(shader, "emissionMap");
	}
	locs.normalMapAvailable = normalMapAvailableLoc;
	locs.metalnessMapAvailable = GetShaderLocation(shader, "metalnessMapAvailable");
	locs.roughnessMapAvailable = GetShaderLocation(shader, "roughnessMapAvailable");
	locs.aoMapAvailable = GetShaderLocation(shader, "aoMapAvailable");
	locs.pbrEnabled = GetShaderLocation(shader, "pbrEnabled");
	locs.metalnessValue = GetShaderLocation(shader, "metalnessValue");
	locs.roughnessValue = GetShaderLocation(shader, "roughnessValue");
	locs.hasEmissionMap = GetShaderLocation(shader, "hasEmissionMap");
	locs.emissiveColor = GetShaderLocation(shader, "emissiveColor");
	locs.viewPos = GetShaderLocation(shader, "viewPos");
	locs.envMap = GetShaderLocation(shader, "envMap");
	locs.envMaxMip = GetShaderLocation(shader, "envMaxMip");
	locs.hasEnvMap = GetShaderLocation(shader, "hasEnvMap");
	locs.envInvRotation = GetShaderLocation(shader, "envInvRotation");
}

void Renderer::setupShaderUniforms()
{
	m_lightPosLoc = GetShaderLocation(m_lightedShader, "lightPosition");
	m_lightColorLoc = GetShaderLocation(m_lightedShader, "lightColor");
	m_normalMapAvailableLoc = GetShaderLocation(m_lightedShader, "normalMapAvailable");
	initPbrShaderLocs(m_lightedShader, m_normalMapAvailableLoc, m_pbrLocs);
	m_isShadedLoc = GetShaderLocation(m_lightedShader, "isShaded");
	m_glowIntensityLoc = GetShaderLocation(m_lightedShader, "glowIntensity");

	Vector3 lightPos = { 100000, 100000, 100000 };
	SetShaderValue(m_lightedShader, m_lightPosLoc, &lightPos, SHADER_UNIFORM_VEC3);

	Vector3 lightColor = { 1.0f, 1.0f, 1.0f };
	SetShaderValue(m_lightedShader, m_lightColorLoc, &lightColor, SHADER_UNIFORM_VEC3);

	if (m_instancedLightedShader.id > 0)
	{
		m_instLightPosLoc = GetShaderLocation(m_instancedLightedShader, "lightPosition");
		m_instLightColorLoc = GetShaderLocation(m_instancedLightedShader, "lightColor");
		m_instancedNormalMapAvailableLoc = GetShaderLocation(m_instancedLightedShader, "normalMapAvailable");
		initPbrShaderLocs(m_instancedLightedShader, m_instancedNormalMapAvailableLoc, m_instPbrLocs);
		m_instIsShadedLoc = GetShaderLocation(m_instancedLightedShader, "isShaded");
		m_instGlowIntensityLoc = GetShaderLocation(m_instancedLightedShader, "glowIntensity");
		SetShaderValue(m_instancedLightedShader, m_instLightPosLoc, &lightPos, SHADER_UNIFORM_VEC3);
		SetShaderValue(m_instancedLightedShader, m_instLightColorLoc, &lightColor, SHADER_UNIFORM_VEC3);
	}

	if (m_skyboxShader.id > 0 && m_skyboxShader.id != rlGetShaderIdDefault())
	{
		if (m_skyboxShader.locs != nullptr)
			m_skyboxShader.locs[SHADER_LOC_MAP_EMISSION] = GetShaderLocation(m_skyboxShader, "emissionMap");
		m_skyboxHasAlbedoMapLoc = GetShaderLocation(m_skyboxShader, "hasAlbedoMap");
		m_skyboxHasEmissionMapLoc = GetShaderLocation(m_skyboxShader, "hasEmissionMap");
		m_skyboxEmissiveColorLoc = GetShaderLocation(m_skyboxShader, "emissiveColor");
	}

	if (m_bloomShader.id > 0)
	{
		m_bloomTexelSizeLoc = GetShaderLocation(m_bloomShader, "texelSize");
		m_bloomIntensLoc = GetShaderLocation(m_bloomShader, "bloomIntensity");
		m_bloomRadiusLoc = GetShaderLocation(m_bloomShader, "bloomRadius");
	}
}

void Renderer::updateFrustum()
{
	Matrix viewMat = rlGetMatrixModelview();
	Matrix projMat = rlGetMatrixProjection();
	Matrix viewProjMat = MatrixMultiply(viewMat, projMat);
	m_currentFrustum = Frustum::fromViewProjection(viewProjMat);
}

void Renderer::updateRenderTarget()
{
	if (!IsWindowReady())
		return;
	const int screenWidth = GetScreenWidth();
	const int screenHeight = GetScreenHeight();
	if (m_sceneTarget.id != 0 && m_sceneTarget.texture.width == screenWidth && m_sceneTarget.texture.height == screenHeight)
		return;
	if (m_sceneTarget.id > 0)
		UnloadRenderTexture(m_sceneTarget);
	if (m_bloomTarget.id > 0)
		UnloadRenderTexture(m_bloomTarget);

	m_sceneTarget = LoadRenderTexture(screenWidth, screenHeight);
	SetTextureWrap(m_sceneTarget.texture, TEXTURE_WRAP_CLAMP);

	const int bloomWidth = std::max(1, screenWidth / 4);
	const int bloomHeight = std::max(1, screenHeight / 4);
	m_bloomTarget = LoadRenderTexture(bloomWidth, bloomHeight);
	SetTextureFilter(m_bloomTarget.texture, TEXTURE_FILTER_BILINEAR);
	SetTextureWrap(m_bloomTarget.texture, TEXTURE_WRAP_CLAMP);
}

bool Renderer::isEntityVisible(entt::entity entity, const physics::Position &pos, const render::RenderBody &body, StrechDat &strech) const
{
	strech = getStrech(entity);
	const float baseRadius = m_context.modelManager.getModelRadius(body.modelID);
	const float maxScale = std::max({body.scale.x, body.scale.y, body.scale.z, 0.01f});
	const float translationLen = Vector3Length(body.translation);
	const float effectiveRadius = baseRadius * maxScale + translationLen + (strech.strech > 1.0f ? strech.strech * maxScale : 0.0f);
	return m_currentFrustum.isSphereInside(pos.value, effectiveRadius);
}

void Renderer::render(float dt, const Camera3D &camera)
{
	m_currentDt = dt;
	m_camera = camera;

	updateRenderTarget();
	BeginTextureMode(m_sceneTarget);
	ClearBackground(Color{0, 0, 0, 0});

	rlDisableColorBlend();
	const SkyEnvironment skyEnv = drawEntitiesWithSkyboxShader();

	const double cameraClipClose = 0.5;
	const float arenaRadius = Vector3Length(m_context.config.globalWorldBounds.getHalfExtents());
	const double cameraClipFar = std::max(1000.0, static_cast<double>(arenaRadius) * 14.0);
	rlSetClipPlanes(cameraClipClose, cameraClipFar);
	BeginMode3D(m_camera);
	updateFrustum();

	handleLightSource();
	bindEnvironmentUniforms(skyEnv);
	drawEntitiesBatched();
	rlEnableColorBlend();

	drawTransparentEntities();
	drawTrails();
	drawBoundaryWarning();
	drawEnergyShield();
	drawDebug();

	EndMode3D();
	EndTextureMode();

	const float bloomIntensity = m_context.config.settings.bloomIntensity;
	if (m_bloomShader.id == 0 || bloomIntensity <= 0.001f)
	{
		ClearBackground(BLACK);
		rlDisableColorBlend();
		DrawTextureRec(m_sceneTarget.texture,
			Rectangle{0.0f, 0.0f, static_cast<float>(m_sceneTarget.texture.width), static_cast<float>(-m_sceneTarget.texture.height)},
			Vector2{0.0f, 0.0f}, WHITE);
		rlDrawRenderBatchActive();
		rlEnableColorBlend();
		return;
	}

	const Vector2 texelSize = { 1.0f / m_sceneTarget.texture.width, 1.0f / m_sceneTarget.texture.height };
	const float bloomRadius = m_context.config.settings.bloomRadius;
	SetShaderValue(m_bloomShader, m_bloomTexelSizeLoc, &texelSize, SHADER_UNIFORM_VEC2);
	SetShaderValue(m_bloomShader, m_bloomIntensLoc, &bloomIntensity, SHADER_UNIFORM_FLOAT);
	SetShaderValue(m_bloomShader, m_bloomRadiusLoc, &bloomRadius, SHADER_UNIFORM_FLOAT);

	BeginTextureMode(m_bloomTarget);
	ClearBackground(Color{0, 0, 0, 0});
	rlDisableColorBlend();
	BeginShaderMode(m_bloomShader);
	DrawTexturePro(m_sceneTarget.texture,
		Rectangle{0.0f, 0.0f, static_cast<float>(m_sceneTarget.texture.width), static_cast<float>(-m_sceneTarget.texture.height)},
		Rectangle{0.0f, 0.0f, static_cast<float>(m_bloomTarget.texture.width), static_cast<float>(m_bloomTarget.texture.height)},
		Vector2{0.0f, 0.0f}, 0.0f, WHITE);
	EndShaderMode();
	rlEnableColorBlend();
	EndTextureMode();

	ClearBackground(BLACK);
	rlDisableColorBlend();
	DrawTextureRec(m_sceneTarget.texture,
		Rectangle{0.0f, 0.0f, static_cast<float>(m_sceneTarget.texture.width), static_cast<float>(-m_sceneTarget.texture.height)},
		Vector2{0.0f, 0.0f}, WHITE);
	rlDrawRenderBatchActive();
	rlEnableColorBlend();

	rlSetBlendMode(BLEND_ADDITIVE);
	DrawTexturePro(m_bloomTarget.texture,
		Rectangle{0.0f, 0.0f, static_cast<float>(m_bloomTarget.texture.width), static_cast<float>(-(m_bloomTarget.texture.height))},
		Rectangle{0.0f, 0.0f, static_cast<float>(m_sceneTarget.texture.width), static_cast<float>(m_sceneTarget.texture.height)},
		Vector2{0.0f, 0.0f}, 0.0f, WHITE);
	rlSetBlendMode(BLEND_ALPHA);
}

void Renderer::drawTrails()
{
	rlDisableDepthMask();
	rlSetBlendMode(BLEND_ADDITIVE);
	rlDisableBackfaceCulling();
	rlBegin(RL_TRIANGLES);

	// 1. Single-emitter trails (Bullets and Missiles)
	auto simpleView = m_context.registry.view<const effect::HasSimpleTrail>();
	for (auto entity : simpleView)
	{
		const auto &trail = simpleView.get<const effect::HasSimpleTrail>(entity);
		if (trail.count < 2) continue;
		if (!m_currentFrustum.isSphereInside(trail.nodes[0].pos, 50.0f)) continue;
		draw_utils::drawSimpleTrail(trail, m_camera);
	}

	// 2. Multi-emitter trails (Spaceship Thrusters)
	auto multiView = m_context.registry.view<const effect::HasMultiTrail>();
	for (auto entity : multiView)
	{
		const auto &trail = multiView.get<const effect::HasMultiTrail>(entity);
		for (std::size_t e = 0; e < trail.emitterCount; ++e) {
			const auto &emitter = trail.emitters[e];
			if (emitter.count < 2) continue;
			if (!m_currentFrustum.isSphereInside(emitter.nodes[0].pos, 50.0f)) continue;
			draw_utils::drawMultiTrailEmitter(emitter, trail, m_camera);
		}
	}

	rlEnd();
	rlEnableBackfaceCulling();
	rlSetBlendMode(BLEND_ALPHA);
	rlEnableDepthMask();
}

void Renderer::handleLightSource()
{
	auto view = m_context.registry.view<physics::Position, render::RenderBody, render::tag::LightSource>();

	for (auto entity : view)
	{
		const physics::Position &pos = view.get<physics::Position>(entity);
		const render::RenderBody &body = view.get<render::RenderBody>(entity);

		Vector3 color = {body.color.r / 255.0f, body.color.g / 255.0f, body.color.b / 255.0f};
		SetShaderValue(m_lightedShader, m_lightPosLoc, &pos.value, SHADER_UNIFORM_VEC3);
		SetShaderValue(m_lightedShader, m_lightColorLoc, &color, SHADER_UNIFORM_VEC3);
		if (m_instancedLightedShader.id > 0)
		{
			SetShaderValue(m_instancedLightedShader, m_instLightPosLoc, &pos.value, SHADER_UNIFORM_VEC3);
			SetShaderValue(m_instancedLightedShader, m_instLightColorLoc, &color, SHADER_UNIFORM_VEC3);
		}
		break ;
	}
}

static Color multiplyTint(Color base, Color tint)
{
	return Color{
		static_cast<unsigned char>((static_cast<int>(base.r) * static_cast<int>(tint.r)) / 255),
		static_cast<unsigned char>((static_cast<int>(base.g) * static_cast<int>(tint.g)) / 255),
		static_cast<unsigned char>((static_cast<int>(base.b) * static_cast<int>(tint.b)) / 255),
		static_cast<unsigned char>((static_cast<int>(base.a) * static_cast<int>(tint.a)) / 255)
	};
}

static bool hasMaterialTexture(const Material &material, int mapType, unsigned int defaultTexId)
{
	if (material.maps == nullptr)
		return false;
	const unsigned int texId = material.maps[mapType].texture.id;
	return texId > 0 && texId != defaultTexId;
}

static void bindMaterialPbrUniforms(
	const Shader &shader,
	const auto &locs,
	const Material &material,
	bool isShaded,
	bool allowMetalness
) {
	constexpr float DEFAULT_ROUGHNESS_FALLBACK = 0.5f;
	const unsigned int defaultTexId = rlGetTextureIdDefault();
	const bool hasNormal = isShaded && hasMaterialTexture(material, MATERIAL_MAP_NORMAL, defaultTexId);
	const bool hasMetal = isShaded && allowMetalness && hasMaterialTexture(material, MATERIAL_MAP_METALNESS, defaultTexId);
	const bool hasRough = isShaded && hasMaterialTexture(material, MATERIAL_MAP_ROUGHNESS, defaultTexId);
	const bool hasAo = isShaded && hasMaterialTexture(material, MATERIAL_MAP_OCCLUSION, defaultTexId);
	const bool hasEmission = hasMaterialTexture(material, MATERIAL_MAP_EMISSION, defaultTexId);
	const int normalVal = hasNormal ? 1 : 0;
	const int metalVal = hasMetal ? 1 : 0;
	const int roughVal = hasRough ? 1 : 0;
	const int aoVal = hasAo ? 1 : 0;
	const int emissionVal = hasEmission ? 1 : 0;
	const int pbrVal = (hasMetal || hasRough || hasAo) ? 1 : 0;
	const float metalScalar = hasMetal ? material.maps[MATERIAL_MAP_METALNESS].value : 0.0f;
	const float roughScalar = hasRough ? material.maps[MATERIAL_MAP_ROUGHNESS].value : DEFAULT_ROUGHNESS_FALLBACK;
	const Color emCol = hasEmission ? material.maps[MATERIAL_MAP_EMISSION].color : BLACK;
	const Vector3 emissiveRgb = {emCol.r / 255.0f, emCol.g / 255.0f, emCol.b / 255.0f};
	SetShaderValue(shader, locs.normalMapAvailable, &normalVal, SHADER_UNIFORM_INT);
	SetShaderValue(shader, locs.metalnessMapAvailable, &metalVal, SHADER_UNIFORM_INT);
	SetShaderValue(shader, locs.roughnessMapAvailable, &roughVal, SHADER_UNIFORM_INT);
	SetShaderValue(shader, locs.aoMapAvailable, &aoVal, SHADER_UNIFORM_INT);
	SetShaderValue(shader, locs.pbrEnabled, &pbrVal, SHADER_UNIFORM_INT);
	SetShaderValue(shader, locs.metalnessValue, &metalScalar, SHADER_UNIFORM_FLOAT);
	SetShaderValue(shader, locs.roughnessValue, &roughScalar, SHADER_UNIFORM_FLOAT);
	SetShaderValue(shader, locs.hasEmissionMap, &emissionVal, SHADER_UNIFORM_INT);
	SetShaderValue(shader, locs.emissiveColor, &emissiveRgb, SHADER_UNIFORM_VEC3);
}

static void bindShaderEnvironment(
	const Shader &shader,
	const auto &locs,
	const Vector3 &viewPos,
	unsigned int envTextureId,
	float envMaxMip,
	const Matrix &envInvRotation
) {
	SetShaderValue(shader, locs.viewPos, &viewPos, SHADER_UNIFORM_VEC3);
	const int hasEnv = (envTextureId > 0) ? 1 : 0;
	SetShaderValue(shader, locs.hasEnvMap, &hasEnv, SHADER_UNIFORM_INT);
	if (hasEnv == 0)
		return;
	// Slot 12 sits above raylib MAX_MATERIAL_MAPS (0..11) so DrawMesh never clobbers it.
	constexpr int ENV_TEXTURE_SLOT = 12;
	rlActiveTextureSlot(ENV_TEXTURE_SLOT);
	rlEnableTexture(envTextureId);
	rlActiveTextureSlot(0);
	SetShaderValue(shader, locs.envMap, &ENV_TEXTURE_SLOT, SHADER_UNIFORM_INT);
	SetShaderValue(shader, locs.envMaxMip, &envMaxMip, SHADER_UNIFORM_FLOAT);
	SetShaderValueMatrix(shader, locs.envInvRotation, envInvRotation);
}

void Renderer::bindEnvironmentUniforms(const SkyEnvironment &skyEnv) const
{
	bindShaderEnvironment(
		m_lightedShader, m_pbrLocs,
		m_camera.position, skyEnv.textureId, skyEnv.maxMip, skyEnv.invRotation
	);
	if (m_instancedLightedShader.id == 0)
		return;
	bindShaderEnvironment(
		m_instancedLightedShader, m_instPbrLocs,
		m_camera.position, skyEnv.textureId, skyEnv.maxMip, skyEnv.invRotation
	);
}

Renderer::StrechDat Renderer::getStrech(entt::entity entity) const {
	StrechDat result = {1.0f, {0, 0, 0}};
	auto [pos, strechComp] = m_context.registry.try_get<physics::Position, render::ModelStrech>(entity);
	if (!pos || !strechComp)
		return result;
	result.dir = Vector3Normalize(pos->value - pos->prevValue);
	result.strech = std::max(1.0f, Vector3Distance(pos->value, pos->prevValue) * strechComp->scale);
	return result;
}

void Renderer::drawEntityModel(const physics::Position &pos, const render::RenderBody &body, StrechDat strech, bool isShaded, float glowIntensity)
{
	Model &model = m_context.modelManager.getModel(body.modelID);
	const int shadedVal = isShaded ? 1 : 0;
	SetShaderValue(m_lightedShader, m_isShadedLoc, &shadedVal, SHADER_UNIFORM_INT);
	SetShaderValue(m_lightedShader, m_glowIntensityLoc, &glowIntensity, SHADER_UNIFORM_FLOAT);
	const bool allowMetalness = m_context.modelManager.allowsStandardMetalness(body.modelID);
	if (model.materials == nullptr || model.meshMaterial == nullptr) {
		return;
	}
	for (int i = 0; i < model.materialCount; i++) {
		model.materials[i].shader = m_lightedShader;
	}

	const float shrink = 1.0f;
	const Vector3 renderScale = body.scale * Vector3{shrink, shrink, strech.strech};
	const Vector3 position = pos.value + Vector3RotateByQuaternion(body.translation, body.rotation) + strech.dir * (-renderScale.z);
	const Matrix mat = MatrixMultiply(
		MatrixScale(renderScale.x, renderScale.y, renderScale.z),
		MatrixMultiply(
			QuaternionToMatrix(QuaternionNormalize(body.rotation)),
			MatrixTranslate(position.x, position.y, position.z)
		)
	);
	const Matrix finalMat = MatrixMultiply(model.transform, mat);
	for (int m = 0; m < model.meshCount; m++) {
		Material &matSlot = model.materials[model.meshMaterial[m]];
		const Color origColor = (matSlot.maps != nullptr) ? matSlot.maps[MATERIAL_MAP_DIFFUSE].color : WHITE;
		if (matSlot.maps != nullptr) {
			matSlot.maps[MATERIAL_MAP_DIFFUSE].color = multiplyTint(origColor, body.color);
		}
		bindMaterialPbrUniforms(m_lightedShader, m_pbrLocs, matSlot, isShaded, allowMetalness);
		DrawMesh(model.meshes[m], matSlot, finalMat);
		if (matSlot.maps != nullptr) {
			matSlot.maps[MATERIAL_MAP_DIFFUSE].color = origColor;
		}
	}
}

void Renderer::drawEntitiesBatched()
{
	for (auto &batch : m_modelBatches) {
		for (auto &grp : batch.groups) {
			grp.transforms.clear();
		}
	}

	auto view = m_context.registry.view<physics::Position, render::RenderBody>(entt::exclude<render::tag::SkyBox, render::tag::Transparent>);

	for (auto entity : view)
	{
		const physics::Position &pos = view.get<physics::Position>(entity);
		const render::RenderBody &body = view.get<render::RenderBody>(entity);
		StrechDat strech{1.0f, {0.0f, 0.0f, 0.0f}};
		const auto *strechComp = m_context.registry.try_get<render::ModelStrech>(entity);
		if (strechComp != nullptr) {
			strech.dir = Vector3Normalize(pos.value - pos.prevValue);
			strech.strech = std::max(1.0f, Vector3Distance(pos.value, pos.prevValue) * strechComp->scale);
		}

		const float baseRadius = m_context.modelManager.getModelRadius(body.modelID);
		const float maxScale = std::max({body.scale.x, body.scale.y, body.scale.z, 0.01f});
		const float translationLen = Vector3Length(body.translation);
		const float effectiveRadius = baseRadius * maxScale + translationLen + (strech.strech > 1.0f ? strech.strech * maxScale : 0.0f);
		if (!m_currentFrustum.isSphereInside(pos.value, effectiveRadius))
			continue;

		const bool isShaded = m_context.registry.all_of<render::tag::Shaded>(entity);
		float glowIntensity = 0.0f;
		const auto *glow = m_context.registry.try_get<render::Glowing>(entity);
		if (glow != nullptr) {
			glowIntensity = glow->intensity;
		} else if (m_context.registry.all_of<render::tag::Glowing>(entity)) {
			glowIntensity = 1.0f;
		}
		const uint32_t glowQuant = static_cast<uint32_t>(std::clamp(glowIntensity, 0.0f, 1.0f) * 255.0f);

		if (body.modelID >= m_modelBatches.size()) {
			m_modelBatches.resize(body.modelID + 1);
		}

		const uint64_t key = (static_cast<uint64_t>(body.color.r) << 24)
			| (static_cast<uint64_t>(body.color.g) << 16)
			| (static_cast<uint64_t>(body.color.b) << 8)
			| static_cast<uint64_t>(body.color.a)
			| (isShaded ? (1ULL << 32) : 0ULL)
			| (static_cast<uint64_t>(glowQuant) << 40);

		auto &batch = m_modelBatches[body.modelID];
		ModelInstanceGroup *targetGroup = nullptr;
		for (auto &grp : batch.groups) {
			if (grp.key == key) {
				targetGroup = &grp;
				break;
			}
		}
		if (targetGroup == nullptr) {
			batch.groups.push_back(ModelInstanceGroup{key, body.color, isShaded, glowIntensity, {}});
			targetGroup = &batch.groups.back();
		}

		const float shrink = 1.0f;
		const Vector3 renderScale = body.scale * Vector3{shrink, shrink, strech.strech};
		const Vector3 position = pos.value + Vector3RotateByQuaternion(body.translation, body.rotation) + strech.dir * (-renderScale.z);

		const Matrix mat = MatrixMultiply(
			MatrixScale(renderScale.x, renderScale.y, renderScale.z),
			MatrixMultiply(
				QuaternionToMatrix(QuaternionNormalize(body.rotation)),
				MatrixTranslate(position.x, position.y, position.z)
			)
		);
		targetGroup->transforms.push_back(mat);
	}

	for (size_t modelId = 0; modelId < m_modelBatches.size(); ++modelId)
	{
		const auto &batch = m_modelBatches[modelId];
		if (batch.groups.empty())
			continue;

		Model &model = m_context.modelManager.getModel(modelId);
		const Matrix modelTransform = model.transform; // Read-only, model.transform is never mutated!
		const bool allowMetalness = m_context.modelManager.allowsStandardMetalness(modelId);

		for (const auto &grp : batch.groups)
		{
			if (grp.transforms.empty())
				continue;

			const bool useInstancing = (grp.transforms.size() > 1) &&
				(m_instancedLightedShader.id > 0);

			// If single instance or unsupported instanced shader, draw standard way
			if (!useInstancing)
			{
				const int shadedVal = grp.shaded ? 1 : 0;
				SetShaderValue(m_lightedShader, m_isShadedLoc, &shadedVal, SHADER_UNIFORM_INT);
				SetShaderValue(m_lightedShader, m_glowIntensityLoc, &grp.glowIntensity, SHADER_UNIFORM_FLOAT);

				for (int i = 0; i < model.materialCount; i++) {
					model.materials[i].shader = m_lightedShader;
					model.materials[i].maps[MATERIAL_MAP_DIFFUSE].color = grp.color;
				}

				for (const Matrix &mat : grp.transforms)
				{
					const Matrix finalMat = MatrixMultiply(modelTransform, mat);
					for (int m = 0; m < model.meshCount; m++) {
						const Material &matSlot = model.materials[model.meshMaterial[m]];
						bindMaterialPbrUniforms(m_lightedShader, m_pbrLocs, matSlot, grp.shaded, allowMetalness);
						DrawMesh(model.meshes[m], matSlot, finalMat);
					}
				}
				continue;
			}

			// Fast-path: Instanced batch rendering for multiple instances
			const int shadedVal = grp.shaded ? 1 : 0;
			SetShaderValue(m_instancedLightedShader, m_instIsShadedLoc, &shadedVal, SHADER_UNIFORM_INT);
			SetShaderValue(m_instancedLightedShader, m_instGlowIntensityLoc, &grp.glowIntensity, SHADER_UNIFORM_FLOAT);

			for (int i = 0; i < model.materialCount; i++) {
				model.materials[i].shader = m_instancedLightedShader;
				model.materials[i].maps[MATERIAL_MAP_DIFFUSE].color = grp.color;
			}

			m_tempTransformBuffer.resize(grp.transforms.size());
			for (size_t idx = 0; idx < grp.transforms.size(); ++idx) {
				m_tempTransformBuffer[idx] = MatrixMultiply(modelTransform, grp.transforms[idx]);
			}

			for (int m = 0; m < model.meshCount; m++) {
				const Material &matSlot = model.materials[model.meshMaterial[m]];
				bindMaterialPbrUniforms(m_instancedLightedShader, m_instPbrLocs, matSlot, grp.shaded, allowMetalness);
				DrawMeshInstanced(
					model.meshes[m],
					matSlot,
					m_tempTransformBuffer.data(),
					static_cast<int>(grp.transforms.size())
				);
			}
		}
	}
}

void Renderer::drawTransparentEntities()
{
	auto view = m_context.registry.view<physics::Position, render::RenderBody, render::tag::Transparent>(entt::exclude<render::tag::SkyBox>);
	if (view.begin() == view.end())
		return;

	rlDisableDepthMask();
	for (auto entity : view)
	{
		const physics::Position &pos = view.get<physics::Position>(entity);
		const render::RenderBody &body = view.get<render::RenderBody>(entity);
		StrechDat strech{1.0f, {0.0f, 0.0f, 0.0f}};
		const auto *strechComp = m_context.registry.try_get<render::ModelStrech>(entity);
		if (strechComp != nullptr) {
			strech.dir = Vector3Normalize(pos.value - pos.prevValue);
			strech.strech = std::max(1.0f, Vector3Distance(pos.value, pos.prevValue) * strechComp->scale);
		}

		const float baseRadius = m_context.modelManager.getModelRadius(body.modelID);
		const float maxScale = std::max({body.scale.x, body.scale.y, body.scale.z, 0.01f});
		const float translationLen = Vector3Length(body.translation);
		const float effectiveRadius = baseRadius * maxScale + translationLen + (strech.strech > 1.0f ? strech.strech * maxScale : 0.0f);
		if (!m_currentFrustum.isSphereInside(pos.value, effectiveRadius))
			continue;

		float glowIntensity = 0.0f;
		const auto *glow = m_context.registry.try_get<render::Glowing>(entity);
		if (glow != nullptr) {
			glowIntensity = glow->intensity;
		} else if (m_context.registry.all_of<render::tag::Glowing>(entity)) {
			glowIntensity = 1.0f;
		}
		const bool isShaded = m_context.registry.all_of<render::tag::Shaded>(entity);
		drawEntityModel(pos, body, strech, isShaded, glowIntensity);
	}
	rlEnableDepthMask();
}

void Renderer::drawEntitiesWithoutShader()
{
	auto view = m_context.registry.view<physics::Position, render::RenderBody>(entt::exclude<render::tag::Shaded, render::tag::SkyBox>);

	for (auto entity : view)
	{
		const physics::Position &pos = view.get<physics::Position>(entity);
		const render::RenderBody &body = view.get<render::RenderBody>(entity);
		StrechDat strech;
		if (!isEntityVisible(entity, pos, body, strech))
			continue;

		Model &model = m_context.modelManager.getModel(body.modelID);
		for (int i = 0; i < model.materialCount; i++) {
			model.materials[i].shader = m_defaultShader;
		}
		drawEntityModel(pos, body, strech);
	}
}

void Renderer::drawEntitiesWithShader()
{
	auto view = m_context.registry.view<physics::Position, render::RenderBody, render::tag::Shaded>();
	for (auto entity : view)
	{
		const physics::Position &pos = view.get<physics::Position>(entity);
		const render::RenderBody &body = view.get<render::RenderBody>(entity);
		StrechDat strech;
		if (!isEntityVisible(entity, pos, body, strech))
			continue;

		Model &model = m_context.modelManager.getModel(body.modelID);
		bool hasNormalMap = false;
		for (int i = 0; i < model.materialCount; i++) {
			model.materials[i].shader = m_lightedShader;
			if (model.materials[i].maps != nullptr && model.materials[i].maps[MATERIAL_MAP_NORMAL].texture.id > 0)
				hasNormalMap = true;
		}
		const int normalMapAvailable = hasNormalMap ? 1 : 0;
		SetShaderValue(m_lightedShader, m_normalMapAvailableLoc, &normalMapAvailable, SHADER_UNIFORM_INT);
		drawEntityModel(pos, body, strech, true, 0.0f);
	}
}

static void drawSkyboxMeshes(
	const Shader &skyboxShader,
	Model &model,
	const physics::Position &pos,
	const render::RenderBody &body,
	int hasAlbedoLoc,
	int hasEmissionLoc,
	int emissiveColorLoc,
	unsigned int defaultTexId
) {
	const Matrix worldMat = MatrixMultiply(
		MatrixScale(body.scale.x, body.scale.y, body.scale.z),
		MatrixMultiply(
			QuaternionToMatrix(QuaternionNormalize(body.rotation)),
			MatrixTranslate(pos.value.x, pos.value.y, pos.value.z)
		)
	);
	const Matrix finalMat = MatrixMultiply(model.transform, worldMat);
	for (int m = 0; m < model.meshCount; m++) {
		Material &matSlot = model.materials[model.meshMaterial[m]];
		const Color origColor = (matSlot.maps != nullptr) ? matSlot.maps[MATERIAL_MAP_DIFFUSE].color : WHITE;
		if (matSlot.maps != nullptr) {
			matSlot.maps[MATERIAL_MAP_DIFFUSE].color = multiplyTint(origColor, body.color);
		}
		const int hasAlbedo = hasMaterialTexture(matSlot, MATERIAL_MAP_DIFFUSE, defaultTexId) ? 1 : 0;
		const int hasEmission = hasMaterialTexture(matSlot, MATERIAL_MAP_EMISSION, defaultTexId) ? 1 : 0;
		const Color emCol = (hasEmission == 1) ? matSlot.maps[MATERIAL_MAP_EMISSION].color : BLACK;
		const Vector3 emissiveRgb = {emCol.r / 255.0f, emCol.g / 255.0f, emCol.b / 255.0f};
		SetShaderValue(skyboxShader, hasAlbedoLoc, &hasAlbedo, SHADER_UNIFORM_INT);
		SetShaderValue(skyboxShader, hasEmissionLoc, &hasEmission, SHADER_UNIFORM_INT);
		SetShaderValue(skyboxShader, emissiveColorLoc, &emissiveRgb, SHADER_UNIFORM_VEC3);
		DrawMesh(model.meshes[m], matSlot, finalMat);
		if (matSlot.maps != nullptr) {
			matSlot.maps[MATERIAL_MAP_DIFFUSE].color = origColor;
		}
	}
}

Renderer::SkyEnvironment Renderer::drawEntitiesWithSkyboxShader()
{
	SkyEnvironment skyEnv{};
	skyEnv.invRotation = MatrixIdentity();
	Camera3D centerCam = m_camera;
	centerCam.position = {0, 0, 0};
	centerCam.target = centerCam.position + Vector3Normalize(m_camera.target - m_camera.position) * 100.0f;

	rlSetClipPlanes(0.1, 2000.0);
	BeginMode3D(centerCam);
	rlDisableDepthMask();
	rlDisableBackfaceCulling();

	const unsigned int defaultTexId = rlGetTextureIdDefault();
	auto view = m_context.registry.view<physics::Position, render::RenderBody, render::tag::SkyBox>();
	for (auto entity : view)
	{
		const physics::Position &pos = view.get<physics::Position>(entity);
		const render::RenderBody &body = view.get<render::RenderBody>(entity);
		Model &model = m_context.modelManager.getModel(body.modelID);
		if (model.materials == nullptr || model.meshMaterial == nullptr)
			continue;
		for (int i = 0; i < model.materialCount; i++) {
			model.materials[i].shader = m_skyboxShader;
			if (skyEnv.textureId != 0 || model.materials[i].maps == nullptr)
				continue;
			const bool hasDiff = hasMaterialTexture(model.materials[i], MATERIAL_MAP_DIFFUSE, defaultTexId);
			const int envSlot = hasDiff ? MATERIAL_MAP_DIFFUSE : MATERIAL_MAP_EMISSION;
			if (!hasDiff && !hasMaterialTexture(model.materials[i], MATERIAL_MAP_EMISSION, defaultTexId))
				continue;
			const Texture2D &tex = model.materials[i].maps[envSlot].texture;
			skyEnv.textureId = tex.id;
			skyEnv.maxMip = static_cast<float>(std::max(0, tex.mipmaps - 1));
			Matrix worldRot = MatrixMultiply(model.transform, QuaternionToMatrix(QuaternionNormalize(body.rotation)));
			worldRot.m12 = 0.0f;
			worldRot.m13 = 0.0f;
			worldRot.m14 = 0.0f;
			skyEnv.invRotation = MatrixInvert(worldRot);
		}
		drawSkyboxMeshes(
			m_skyboxShader, model, pos, body,
			m_skyboxHasAlbedoMapLoc, m_skyboxHasEmissionMapLoc, m_skyboxEmissiveColorLoc, defaultTexId
		);
	}

	rlEnableBackfaceCulling();
	rlEnableDepthMask();
	EndMode3D();
	return skyEnv;
}

void Renderer::drawEnergyShield()
{
	auto view = m_context.registry.view<physics::Position, render::RenderBody, combat::EnergyShield>();
	const t_model_id model = m_context.modelManager.loadModel("assets/Models/shield/spherical_hex_force_field.glb", 0.01f);

	for (auto [entity, pos, body, shield] : view.each())
	{
		if (shield.activeTimer <= 0.0f || shield.hp < 10)
			continue;
		const float scale = std::max(body.scale.x, std::max(body.scale.y, body.scale.z)) * 4;
		if (!m_currentFrustum.isSphereInside(pos.value, scale))
			continue;

		m_context.modelManager.getModel(body.modelID).materials[0].shader = m_defaultShader;

		const Color color = ColorAlpha(SKYBLUE, (0.1 + 0.5 * shield.hp / shield.maxHp) * (shield.activeTimer / shield.activeDuration));
		DrawModel(m_context.modelManager.getModel(model), pos.value, scale, color);
	}
}

static void drawBoundaryFaceGrid(
	const geometry::BBox &bounds,
	Vector3 playerPos,
	Vector3 planeCenter,
	Vector3 toBoundaryUnit,
	float intensity
) {
	Vector3 right, up;
	if (std::abs(toBoundaryUnit.y) < 0.9f) {
		right = Vector3Normalize(Vector3CrossProduct(toBoundaryUnit, {0, 1, 0}));
	} else {
		right = Vector3Normalize(Vector3CrossProduct(toBoundaryUnit, {1, 0, 0}));
	}
	up = Vector3Normalize(Vector3CrossProduct(right, toBoundaryUnit));

	const float gridSize = 200.0f;
	const float gridTileSize = 20.0f;
	const int linesPerSide = static_cast<int>(gridSize / gridTileSize) + 1;
	const float halfGrid = gridSize * 0.5f;

	const Vector3 playerProjection = playerPos * (Vector3Ones - toBoundaryUnit * toBoundaryUnit);
	const float rightOffset = fmodf(Vector3DotProduct(playerProjection, right), gridTileSize);
	const float upOffset = fmodf(Vector3DotProduct(playerProjection, up), gridTileSize);

	const float alpha = intensity * 0.3f;
	const Color warningColor = ColorAlpha(WHITE, alpha);

	for (int i = 0; i < linesPerSide; i++) {
		const float linePos = (i * gridTileSize) - halfGrid - upOffset;
		const Vector3 lineStart = bounds.clamp(planeCenter + right * (-halfGrid - rightOffset) + up * linePos);
		const Vector3 lineEnd = bounds.clamp(planeCenter + right * (halfGrid - rightOffset) + up * linePos);
		DrawLine3D(lineStart, lineEnd, warningColor);
	}

	for (int i = 0; i < linesPerSide; i++) {
		const float linePos = (i * gridTileSize) - halfGrid - rightOffset;
		const Vector3 lineStart = bounds.clamp(planeCenter + right * linePos + up * (-halfGrid - upOffset));
		const Vector3 lineEnd = bounds.clamp(planeCenter + right * linePos + up * (halfGrid - upOffset));
		DrawLine3D(lineStart, lineEnd, warningColor);
	}
}

void Renderer::drawBoundaryWarning()
{
	if (!m_context.registry.valid(m_context.currentPlayer))
		return;
	
	const auto posPtr = m_context.registry.try_get<physics::Position>(m_context.currentPlayer);
	if (posPtr == nullptr)
		return;
	
	const Vector3 playerPos = posPtr->value;
	const config::Arena *arena = m_context.config.findArenaContaining(playerPos);
	if (arena == nullptr) {
		arena = m_context.config.getPrimaryBattleArena();
	}
	if (arena == nullptr)
		return;
	const geometry::BBox &bounds = arena->bounds;
	const Vector3 center = bounds.getCenter();
	const Vector3 halfExtents = bounds.getHalfExtents();
	
	const Vector3 axes[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
	const float playerCoords[3] = {playerPos.x, playerPos.y, playerPos.z};
	const float centerCoords[3] = {center.x, center.y, center.z};
	const float halfExtentCoords[3] = {halfExtents.x, halfExtents.y, halfExtents.z};
	const float minCoords[3] = {bounds.min.x, bounds.min.y, bounds.min.z};
	const float maxCoords[3] = {bounds.max.x, bounds.max.y, bounds.max.z};
	
	for (int axis = 0; axis < 3; axis++) {
		const float currentPos = playerCoords[axis];
		const float softBoundaryStart = halfExtentCoords[axis] * 0.5f;
		const float warningZone = halfExtentCoords[axis] - softBoundaryStart;
		if (warningZone <= 0.0f)
			continue;

		float excess = 0.0f;
		float direction = 0.0f;
		float boundaryCoord = 0.0f;

		if (currentPos > centerCoords[axis] + softBoundaryStart) {
			excess = currentPos - (centerCoords[axis] + softBoundaryStart);
			direction = 1.0f;
			boundaryCoord = maxCoords[axis];
		} else if (currentPos < centerCoords[axis] - softBoundaryStart) {
			excess = (centerCoords[axis] - softBoundaryStart) - currentPos;
			direction = -1.0f;
			boundaryCoord = minCoords[axis];
		} else {
			continue;
		}

		const float intensity = std::min(1.0f, excess / warningZone);
		if (intensity <= 0.0f)
			continue;
		
		const Vector3 toBoundaryUnit = axes[axis] * direction;
		const Vector3 planeCenter = playerPos * (Vector3Ones - toBoundaryUnit * toBoundaryUnit) + axes[axis] * boundaryCoord;
		drawBoundaryFaceGrid(bounds, playerPos, planeCenter, toBoundaryUnit, intensity);
	}
}

void Renderer::drawDebug()
{
	if (!m_context.config.debug.showTarget)
		return;

	auto view = m_context.registry.view<physics::Position, spaceship::TargetRotation>();
	for (auto [entity, pos, tRot] : view.each())
	{
		const Vector3 start = pos.value;
		const Vector3 forward = getForwardVector(tRot.value);

		const Vector3 end = start + forward * 15.0f;

		DrawCylinderEx(start, end, 0.2f, 0.2f, 8, RED);
		DrawCylinderEx(end, end + forward * 3.0f, 0.6f, 0.0f, 8, RED);
	}
}
