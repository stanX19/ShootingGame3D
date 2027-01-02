#version 330

in vec3 fragPosition;
in vec3 fragLocalPos;
in vec2 fragTexCoord;
in vec3 fragNormal;
in vec3 fragLightDir;
in vec4 fragColor;

out vec4 finalColor;

uniform vec3 lightColor;
uniform vec4 colDiffuse;
uniform sampler2D texture0;
uniform sampler2D texture1;
uniform sampler2D texture2;
uniform sampler2D roughnessMap;
uniform sampler2D aoMap;
uniform sampler2D emissionMap;
uniform sampler2D envMap;
uniform float envMaxMip;
uniform vec3 viewPos;
uniform mat4 envInvRotation;
uniform int normalMapAvailable;
uniform int metalnessMapAvailable;
uniform int roughnessMapAvailable;
uniform int aoMapAvailable;
uniform int pbrEnabled;
uniform float metalnessValue;
uniform float roughnessValue;
uniform int hasEmissionMap;
uniform vec3 emissiveColor;
uniform int hasEnvMap;
uniform int isShaded;
uniform float glowIntensity;

const float PI = 3.14159265;
const float INV_PI = 0.31830989;
const float INV_TWO_PI = 0.15915494;
const float EPSILON = 0.0001;
const float GAMMA = 2.2;
const float INV_GAMMA = 1.0 / 2.2;
const float DIELECTRIC_F0 = 0.04;
const float MIN_ROUGHNESS = 0.06;
const float MIN_NDOTV = 0.001;
const float MIN_SPEC_DENOM = 0.00000001;
const float DIRECT_LIGHT_INTENSITY = 3.0;
const float ENV_REFLECTION_GAIN = 5.5;
const float ENV_REFLECTION_FLOOR = 0.08;
const float ENV_DIFFUSE_AMBIENT = 0.22;
const float ENV_DIFFUSE_BOUNCE = 1.2;
const float ENV_ROUGH_ATTEN = 0.45;
const float ENV_UV_V_MIN = 0.002;
const float ENV_UV_V_MAX = 0.998;
const float SANDPAPER_GRIT_FREQ = 240.0;
const float SANDPAPER_NORMAL_STRENGTH = 0.22;
const float SANDPAPER_ROUGH_MOD = 0.14;
const float SANDPAPER_FADE_SCALE = 0.45;
const float SANDPAPER_MIN_ROUGH = 0.22;
const float SANDPAPER_FULL_ROUGH = 0.34;
const float INV_UINT_MAX = 1.0 / 4294967295.0;

vec3 getSurfaceNormal(vec3 geometricNormal) {
	if (normalMapAvailable == 0)
		return geometricNormal;

	vec3 positionDx = dFdx(fragPosition);
	vec3 positionDy = dFdy(fragPosition);
	vec2 texcoordDx = dFdx(fragTexCoord);
	vec2 texcoordDy = dFdy(fragTexCoord);
	float determinant = texcoordDx.x * texcoordDy.y - texcoordDx.y * texcoordDy.x;
	if (abs(determinant) < 0.000000000001)
		return geometricNormal;

	vec3 tangent = normalize(positionDx * texcoordDy.y - positionDy * texcoordDx.y);
	tangent = normalize(tangent - geometricNormal * dot(geometricNormal, tangent));
	vec3 bitangent = normalize(cross(geometricNormal, tangent));
	vec3 tangentNormal = texture(texture2, fragTexCoord).rgb * 2.0 - 1.0;
	return normalize(tangent * tangentNormal.x + bitangent * tangentNormal.y + geometricNormal * tangentNormal.z);
}

vec3 safeNormalize(vec3 vec, vec3 fallback) {
	float len = length(vec);
	if (len <= EPSILON)
		return fallback;
	return vec / len;
}

float hashCell(ivec3 p, uint seed) {
	uint h = uint(p.x) * 374761393u + uint(p.y) * 668265263u + uint(p.z) * 2147483647u + seed;
	h = (h ^ (h >> 13u)) * 1274126177u;
	h = h ^ (h >> 16u);
	return float(h) * INV_UINT_MAX;
}

vec3 evaluatePbrLite(vec3 baseSrgb, vec3 norm, vec3 lightDir) {
	vec3 baseLinear = pow(max(baseSrgb, vec3(0.0)), vec3(GAMMA));
	float metalness = metalnessMapAvailable == 1
		? clamp(texture(texture1, fragTexCoord).r * metalnessValue, 0.0, 1.0)
		: clamp(metalnessValue, 0.0, 1.0);
	float roughness = roughnessMapAvailable == 1
		? clamp(texture(roughnessMap, fragTexCoord).r * roughnessValue, MIN_ROUGHNESS, 1.0)
		: clamp(roughnessValue, MIN_ROUGHNESS, 1.0);
	float ao = aoMapAvailable == 1
		? clamp(texture(aoMap, fragTexCoord).r, 0.0, 1.0)
		: 1.0;

	// Object-space discrete sandpaper grit: zero smooth hills/dents, stays glued to moving ships,
	// fades cleanly via fwidth at distance, and leaves glossy canopy glass smooth.
	vec3 gritCoord = fragLocalPos * SANDPAPER_GRIT_FREQ;
	vec3 gritFw = fwidth(gritCoord);
	float gritFade = 1.0 - clamp(max(max(gritFw.x, gritFw.y), gritFw.z) * SANDPAPER_FADE_SCALE, 0.0, 1.0);
	float gritMask = smoothstep(SANDPAPER_MIN_ROUGH, SANDPAPER_FULL_ROUGH, roughness) * gritFade;
	if (gritMask > 0.001) {
		ivec3 cell = ivec3(floor(gritCoord));
		vec3 jitter = vec3(
			hashCell(cell, 101u),
			hashCell(cell, 211u),
			hashCell(cell, 307u)
		) * 2.0 - 1.0;
		jitter -= norm * dot(jitter, norm);
		norm = safeNormalize(norm + jitter * (SANDPAPER_NORMAL_STRENGTH * gritMask), norm);
		float roughSparkle = hashCell(cell, 409u) - 0.5;
		roughness = clamp(roughness + roughSparkle * SANDPAPER_ROUGH_MOD * gritMask, MIN_ROUGHNESS, 1.0);
	}

	vec3 viewDir = safeNormalize(viewPos - fragPosition, norm);
	vec3 halfVec = safeNormalize(lightDir + viewDir, norm);
	float nDotL = max(dot(norm, lightDir), 0.0);
	float nDotV = max(dot(norm, viewDir), MIN_NDOTV);
	float nDotH = max(dot(norm, halfVec), 0.0);
	float hDotV = clamp(dot(halfVec, viewDir), 0.0, 1.0);

	vec3 f0 = mix(vec3(DIELECTRIC_F0), baseLinear, metalness);
	float alpha = roughness * roughness;
	float alpha2 = alpha * alpha;
	float denom = nDotH * nDotH * (alpha2 - 1.0) + 1.0;
	float distGgx = alpha2 / max(PI * denom * denom, MIN_SPEC_DENOM);

	float geomK = ((roughness + 1.0) * (roughness + 1.0)) * 0.125;
	float geom = (nDotV / (nDotV * (1.0 - geomK) + geomK))
		* (nDotL / (nDotL * (1.0 - geomK) + geomK));
	vec3 fresnel = f0 + (1.0 - f0) * pow(1.0 - hDotV, 5.0);

	vec3 specular = (distGgx * geom * fresnel) / max(4.0 * nDotV * nDotL, MIN_NDOTV);
	vec3 kD = (1.0 - fresnel) * (1.0 - metalness);
	vec3 direct = (kD * baseLinear * INV_PI + specular) * lightColor * nDotL * DIRECT_LIGHT_INTENSITY;

	vec3 envLinear = vec3(0.0);
	if (hasEnvMap == 1) {
		vec3 reflDir = safeNormalize((envInvRotation * vec4(reflect(-viewDir, norm), 0.0)).xyz, norm);
		// Matches inside_galaxy_skybox_hdri_360_panorama.glb sphere UV convention (both U and V inverted).
		vec2 envUv = vec2(
			0.5 - atan(reflDir.z, reflDir.x) * INV_TWO_PI,
			clamp(0.5 - asin(clamp(reflDir.y, -1.0, 1.0)) * INV_PI, ENV_UV_V_MIN, ENV_UV_V_MAX)
		);
		vec3 envSrgb = textureLod(envMap, envUv, roughness * envMaxMip).rgb;
		envLinear = pow(max(envSrgb, vec3(0.0)), vec3(GAMMA));
	}

	float clampedNdotV = clamp(nDotV, 0.0, 1.0);
	vec3 envFresnel = f0 + (max(vec3(1.0 - roughness), f0) - f0) * pow(1.0 - clampedNdotV, 5.0);
	vec3 envSpec = (envLinear * ENV_REFLECTION_GAIN + vec3(ENV_REFLECTION_FLOOR))
		* envFresnel * (1.0 - roughness * ENV_ROUGH_ATTEN) * ao;
	vec3 envDiff = kD * baseLinear * (lightColor * ENV_DIFFUSE_AMBIENT + envLinear * ENV_DIFFUSE_BOUNCE) * ao;
	vec3 linearRgb = direct + envDiff + envSpec;
	vec3 mapped = linearRgb / (linearRgb + vec3(1.0));
	return pow(max(mapped, vec3(0.0)), vec3(INV_GAMMA));
}

void main() {
	vec4 texelColor = texture(texture0, fragTexCoord);
	vec4 baseColor = texelColor * colDiffuse * fragColor;

	vec3 rgb = baseColor.rgb;
	if (isShaded == 1) {
		vec3 norm = getSurfaceNormal(normalize(fragNormal));
		vec3 lightDir = normalize(fragLightDir);
		if (pbrEnabled == 1) {
			rgb = evaluatePbrLite(baseColor.rgb, norm, lightDir);
		} else {
			float diff = max(dot(norm, lightDir), 0.0);  // how much direct light
			vec3 diffuse = diff * lightColor;
			vec3 ambientLight = 0.1 * lightColor;
			vec3 lightingEffect = (ambientLight + diffuse) * baseColor.rgb;
			rgb = mix(baseColor.rgb, lightingEffect, 0.6);  // 60% original color, 40% lighting
		}
	}

	vec3 emissive = vec3(0.0);
	if (hasEmissionMap == 1) {
		emissive = texture(emissionMap, fragTexCoord).rgb * emissiveColor;
	}
	rgb += emissive;
	float emission = max(glowIntensity, max(emissive.r, max(emissive.g, emissive.b)));

	finalColor = vec4(rgb, emission);
}
