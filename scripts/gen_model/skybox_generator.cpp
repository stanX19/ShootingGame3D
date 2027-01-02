#include "skybox_generator.hpp"
#include "skybox_features.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <stdexcept>
#include <thread>

namespace {
	struct DustSample {
		gen_model::gen_types::Point3 q{};
		float duP = 0.0f;
		float dvP = 0.0f;
		float dnP = 0.0f;
		float dustLong = 0.0f;
		float dustSoft = 0.0f;
		float smoke = 0.0f;
		float dustField = 0.0f;
	};

	struct PrecomputedPreset {
		const gen_model::skybox::Preset* preset = nullptr;
		std::uint32_t baseSeed = 0;
		gen_model::skybox::noise::Basis galBasis{};
		gen_model::gen_types::Point3 amberDir{};
		gen_model::gen_types::Point3 tealDir{};
		gen_model::gen_types::Point3 voidDir{};
		gen_model::gen_types::Point3 secDir{};
		gen_model::skybox::noise::Color3 dt0Unit{};
		gen_model::skybox::noise::Color3 dt1Unit{};
		float adU = 0.0f;
		float adV = 0.0f;
		float adN = 0.0f;
		std::vector<gen_model::skybox::noise::Basis> galaxyBases;
	};

	struct ClusterAnchor {
		gen_model::gen_types::Point3 dir{};
		gen_model::skybox::noise::Color3 tint{};
	};

	struct StarTier {
		int count = 0;
		float galBias = 0.0f;
		float sigmaPx = 0.36f;
		float bMin = 0.2f;
		float bMax = 1.0f;
		float dustDepth = 1.0f;
		bool addGlow = false;
	};

	int wrapCol(int x, int width) {
		const int m = x % width;
		return (m < 0) ? (m + width) : m;
	}

	int workerThreadCount(int rowCount) {
		const unsigned int hw = std::thread::hardware_concurrency();
		const int maxThreads = (hw > 0U) ? static_cast<int>(hw) : 4;
		return std::max(1, std::min(maxThreads, rowCount));
	}

	PrecomputedPreset preparePreset(const gen_model::skybox::Preset& preset) {
		PrecomputedPreset ctx;
		ctx.preset = &preset;
		ctx.baseSeed = preset.seed * 17U + 101U;
		ctx.galBasis = gen_model::skybox::noise::makeBasis(preset.galNormal);
		ctx.amberDir = gen_model::skybox::noise::normalizeVec(preset.amberDir);
		ctx.tealDir = gen_model::skybox::noise::normalizeVec(preset.tealDir);
		ctx.voidDir = gen_model::skybox::noise::normalizeVec(preset.voidDir);
		ctx.secDir = gen_model::skybox::noise::normalizeVec(preset.secDir);
		const float dt0Lum = std::max(gen_model::skybox::noise::lumaColor(preset.driftTints[0]), 1e-4f);
		const float dt1Lum = std::max(gen_model::skybox::noise::lumaColor(preset.driftTints[1]), 1e-4f);
		ctx.dt0Unit = gen_model::skybox::noise::mulColor(preset.driftTints[0], 1.0f / dt0Lum);
		ctx.dt1Unit = gen_model::skybox::noise::mulColor(preset.driftTints[1], 1.0f / dt1Lum);
		ctx.adU = gen_model::gen_types::dot(ctx.amberDir, ctx.galBasis.u);
		ctx.adV = gen_model::gen_types::dot(ctx.amberDir, ctx.galBasis.v);
		ctx.adN = gen_model::gen_types::dot(ctx.amberDir, ctx.galBasis.n);

		ctx.galaxyBases.reserve(preset.galaxies.size());
		for (const auto& gal : preset.galaxies) {
			const auto c = gen_model::skybox::noise::normalizeVec(gal.dir);
			const auto tAx = gen_model::skybox::noise::normalizeVec(gal.tilt);
			const auto u0 = gen_model::skybox::noise::normalizeVec(gen_model::gen_types::cross(tAx, c));
			const auto v0 = gen_model::skybox::noise::normalizeVec(gen_model::gen_types::cross(c, u0));
			const float cr = std::cos(gal.roll);
			const float sr = std::sin(gal.roll);
			ctx.galaxyBases.push_back({u0 * cr + v0 * sr, u0 * -sr + v0 * cr, c});
		}
		return ctx;
	}

	DustSample evalDustGeometry(gen_model::gen_types::Point3 dir, const PrecomputedPreset& ctx) {
		const auto& preset = *ctx.preset;
		const std::uint32_t s = ctx.baseSeed;
		const float wx = gen_model::skybox::noise::fbm3(dir.x * 1.45f + 3.1f, dir.y * 1.45f - 1.7f, dir.z * 1.45f + 0.9f, s + 11U, 3) - 0.5f;
		const float wy = gen_model::skybox::noise::fbm3(dir.x * 1.45f - 2.3f, dir.y * 1.45f + 4.1f, dir.z * 1.45f - 1.2f, s + 29U, 3) - 0.5f;
		const float wz = gen_model::skybox::noise::fbm3(dir.x * 1.45f + 1.4f, dir.y * 1.45f + 0.8f, dir.z * 1.45f - 3.6f, s + 47U, 3) - 0.5f;
		const gen_model::gen_types::Point3 q{dir.x + wx * preset.warp, dir.y + wy * preset.warp, dir.z + wz * preset.warp};
		const float duP = gen_model::gen_types::dot(q, ctx.galBasis.u);
		const float dvP = gen_model::gen_types::dot(q, ctx.galBasis.v);
		const float dnP = gen_model::gen_types::dot(q, ctx.galBasis.n);
		const float dustLong = gen_model::skybox::noise::fbm3(duP * 1.65f + 1.1f, dvP * 1.65f - 0.8f, dnP * 4.2f + 2.0f, s + 521U, 5);
		const float dustSoft = gen_model::skybox::noise::billowFbm3(dir.x * 2.45f - 1.2f, dir.y * 2.45f + 0.7f, dir.z * 2.45f + 1.9f, s + 631U, 5);
		const float smoke = gen_model::skybox::noise::billowFbm3(dir.x * 6.2f - 3.7f, dir.y * 6.2f + 2.9f, dir.z * 6.2f - 1.4f, s + 419U, 4);
		return {q, duP, dvP, dnP, dustLong, dustSoft, smoke, dustLong * 0.54f + dustSoft * 0.30f + smoke * 0.16f};
	}

	struct FieldFactors {
		float broad = 0.0f;
		float wisps = 0.0f;
		float fine = 0.0f;
		float bandWide = 0.0f;
		float bandCore = 0.0f;
		float amberLobe = 0.0f;
		float amberTight = 0.0f;
		float tealLobe = 0.0f;
		float dotAmber = 0.0f;
		float dotTeal = 0.0f;
		float voidAtten = 1.0f;
		float dustSoft = 0.0f;
	};

	gen_model::skybox::noise::Color3 evalArchetypeNebula(
		const gen_model::skybox::Preset& p,
		const FieldFactors& f
	) {
		gen_model::skybox::noise::Color3 rgb{};
		if (p.archetype == gen_model::skybox::Archetype::MilkyWay) {
			const float tealDensity = f.bandWide * (0.28f + 0.90f * gen_model::skybox::noise::smoothstep(0.28f, 0.85f, f.broad) + 0.65f * f.wisps) * f.voidAtten;
			const float cobaltCloud = std::pow(gen_model::skybox::noise::clamp01(f.broad * 0.65f + f.wisps * 0.35f), 1.7f) * (0.35f + 0.95f * f.bandWide);
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.cobaltCol, cobaltCloud * f.voidAtten));
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.tealCol, tealDensity * (0.45f + 0.85f * f.tealLobe)));
			const float filMask = std::pow(gen_model::skybox::noise::clamp01(f.fine * 0.6f + f.wisps * 0.4f), 3.6f) * (0.25f + 1.15f * f.bandCore) * f.voidAtten;
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.cyanFilament, filMask));
			const float coreSculpt = std::pow(std::clamp(0.35f + 0.85f * f.wisps + 0.45f * f.broad, 0.0f, 1.4f), 1.35f);
			const float coreCavern = gen_model::skybox::noise::smoothstep(0.28f, 0.78f, f.dustSoft * 0.55f + f.broad * 0.45f);
			const float heroGas = f.amberLobe * (0.20f + 1.05f * f.bandWide) * coreSculpt * (0.65f + 0.55f * coreCavern)
				+ f.amberTight * (0.35f + 0.95f * std::pow(gen_model::skybox::noise::clamp01(f.wisps * 0.7f + f.fine * 0.3f), 1.45f)) * coreCavern;
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.amberCol, heroGas));
			const float goldW = f.amberTight * std::pow(gen_model::skybox::noise::clamp01(f.fine * 0.6f + f.wisps * 0.4f), 1.7f) * (0.35f + 0.90f * coreCavern);
			return gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.goldCoreCol, goldW));
		}
		if (p.archetype == gen_model::skybox::Archetype::NebulaPillars) {
			const float nebEnv = std::pow(gen_model::skybox::noise::clamp01(f.broad * 0.62f + f.wisps * 0.38f), 1.35f);
			const float lobeWarm = std::pow(f.dotAmber, 1.85f) * nebEnv * (0.55f + 0.75f * gen_model::skybox::noise::smoothstep(0.30f, 0.80f, f.dustSoft));
			const float lobeCool = std::pow(f.dotTeal, 1.55f) * std::pow(gen_model::skybox::noise::clamp01(f.broad * 0.55f + f.wisps * 0.45f), 1.55f) * f.voidAtten;
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.tealCol, lobeCool * 0.95f));
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.cobaltCol, lobeCool * 0.65f * f.broad));
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.amberCol, lobeWarm * 1.15f));
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.goldCoreCol, f.amberTight * std::pow(gen_model::skybox::noise::clamp01(f.fine * 0.55f + f.wisps * 0.45f), 1.8f)));
			const float edgeFil = std::pow(gen_model::skybox::noise::clamp01(f.fine), 3.4f) * (0.55f * lobeWarm + 0.85f * lobeCool);
			return gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.cyanFilament, edgeFil));
		}
		if (p.archetype == gen_model::skybox::Archetype::BlackHole) {
			const float nebEnv = std::pow(gen_model::skybox::noise::clamp01(f.broad * 0.62f + f.wisps * 0.38f), 1.32f);
			const float bgHero = std::pow(f.dotAmber, 1.45f) * nebEnv * (0.72f + 0.68f * gen_model::skybox::noise::smoothstep(0.28f, 0.82f, f.dustSoft));
			const float bgCool = std::pow(f.dotTeal, 1.35f) * std::pow(gen_model::skybox::noise::clamp01(f.broad * 0.58f + f.wisps * 0.42f), 1.45f) * f.voidAtten;
			const float bgHalo = f.bandWide * (0.35f + 0.75f * f.broad) * f.voidAtten;
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.cobaltCol, bgCool * 0.95f + bgHalo * 0.55f));
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.tealCol, bgCool * 0.75f + bgHalo * 0.42f));
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.amberCol, bgHero * 1.15f));
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.goldCoreCol, f.amberTight * std::pow(gen_model::skybox::noise::clamp01(f.fine * 0.5f + f.wisps * 0.5f), 1.6f) * 0.65f));
			return gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.cyanFilament, std::pow(f.dotAmber, 2.2f) * std::pow(gen_model::skybox::noise::clamp01(f.fine), 2.6f) * 0.55f));
		}
		const float ambient = std::pow(gen_model::skybox::noise::clamp01(f.broad * 0.68f + f.wisps * 0.32f), 1.85f)
			* (0.35f + 0.72f * f.amberLobe + 0.50f * f.tealLobe) * f.voidAtten;
		rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.cobaltCol, ambient * 0.95f));
		rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.tealCol, ambient * 0.60f * f.bandWide));
		return gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.amberCol, std::pow(f.dotAmber, 1.8f) * (0.20f + 0.60f * f.wisps) * 0.28f));
	}

	gen_model::skybox::noise::Color3 evalLobesAndPockets(
		gen_model::gen_types::Point3 dir,
		const PrecomputedPreset& ctx,
		const DustSample& dg,
		float broad,
		float wisps
	) {
		const auto& p = *ctx.preset;
		const float dotSec = gen_model::skybox::noise::clamp01(gen_model::gen_types::dot(dir, ctx.secDir));
		auto rgb = gen_model::skybox::noise::mulColor(p.secCol, std::pow(dotSec, p.secPower) * (0.35f + 0.85f * wisps));
		for (const auto& lobe : p.extraLobes) {
			const float lDot = gen_model::skybox::noise::clamp01(gen_model::gen_types::dot(dir, lobe.dir));
			const float lW = std::pow(lDot, lobe.power) * (0.30f + 0.75f * broad + 0.40f * wisps);
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(lobe.col, lW));
		}
		const float pocketTex = gen_model::skybox::noise::clamp01(wisps * (0.45f + 0.55f * dg.smoke) * (0.55f + 0.45f * broad));
		for (const auto& pkt : p.colorPockets) {
			const float pDot = gen_model::skybox::noise::clamp01(gen_model::gen_types::dot(dir, pkt.dir));
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(pkt.col, std::pow(pDot, pkt.power) * pocketTex));
		}
		return rgb;
	}

	gen_model::skybox::noise::Color3 applyDustAndRim(
		gen_model::skybox::noise::Color3 rgb,
		gen_model::gen_types::Point3 dir,
		const PrecomputedPreset& ctx,
		const DustSample& dg,
		const FieldFactors& f,
		float absLat,
		float broad,
		float grainMod,
		float drift2
	) {
		const auto& p = *ctx.preset;
		const float db = (absLat + (dg.dustLong - 0.5f) * 0.22f) / p.dustWidth;
		const float dustBelt = (p.archetype == gen_model::skybox::Archetype::MilkyWay)
			? std::exp(-db * db)
			: (0.35f + 0.65f * f.amberLobe);
		const float dustStruct = gen_model::skybox::noise::smoothstep(p.dustThresh, 0.86f, dg.dustField);
		const float dustDensity = dustBelt * dustStruct * (0.45f + 0.90f * (f.amberLobe + 0.50f * f.tealLobe));
		const float archDustScale = (p.archetype == gen_model::skybox::Archetype::MilkyWay) ? 1.0f : 0.70f;
		const float transmittance = std::exp(-dustDensity * p.dustStrength * archDustScale);
		const float dustLitTap = gen_model::skybox::noise::fbm3(
			(dg.duP + ctx.adU * 0.085f) * 1.65f + 1.1f,
			(dg.dvP + ctx.adV * 0.085f) * 1.65f - 0.8f,
			(dg.dnP + ctx.adN * 0.085f) * 4.2f + 2.0f,
			ctx.baseSeed + 521U, 5
		);
		const float backlitEdge = gen_model::skybox::noise::clamp01((dg.dustLong - dustLitTap) * 6.5f)
			* dustBelt * gen_model::skybox::noise::smoothstep(p.dustThresh - 0.08f, p.dustThresh + 0.18f, dg.dustField);
		const auto rimCol = gen_model::skybox::noise::addColor(
			gen_model::skybox::noise::mulColor(p.goldCoreCol, 0.72f), gen_model::skybox::noise::mulColor(p.cyanFilament, 0.28f)
		);
		const auto coolRimCol = gen_model::skybox::noise::addColor(
			gen_model::skybox::noise::mulColor(p.cyanFilament, 0.55f), gen_model::skybox::noise::mulColor(p.secCol, 0.45f)
		);
		const auto coolWhisper = gen_model::skybox::noise::mulColor(coolRimCol, (1.0f - f.amberTight) * f.amberLobe * f.wisps * drift2 * 0.14f);
		rgb = gen_model::skybox::noise::mulColor(gen_model::skybox::noise::addColor(rgb, coolWhisper), grainMod * transmittance);
		rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.dustTint, dustDensity * p.dustRimGain));
		rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(rimCol, backlitEdge * (0.095f + 0.22f * f.amberLobe)));
		const float zDiff = (std::clamp(dir.y, -1.0f, 1.0f) - 0.92f) / 0.18f;
		return gen_model::skybox::noise::addColor(rgb, gen_model::skybox::noise::mulColor(p.zenithCol, std::exp(-zDiff * zDiff) * (0.45f + 0.55f * broad) * p.zenithGlow));
	}

	gen_model::skybox::noise::Color3 evalFillerScatter(
		gen_model::gen_types::Point3 dir,
		const PrecomputedPreset& ctx,
		const DustSample& dg,
		float broad,
		float wisps,
		float puffB,
		float midBreakup,
		float drift1,
		float drift2
	) {
		gen_model::skybox::noise::Color3 scatter{};
		const float cloudTex = std::clamp(
			gen_model::skybox::noise::smoothstep(0.24f, 0.80f, broad) * (0.35f + 0.85f * wisps) * (0.68f + 0.52f * midBreakup),
			0.0f, 1.2f
		);
		const float wD0 = drift1 * (0.42f + 0.58f * dg.smoke) * 0.20f;
		const float wD1 = (1.0f - drift1) * drift2 * (0.42f + 0.58f * puffB) * 0.20f;
		const float wSum = std::clamp(wD0 + wD1, 0.0f, 0.22f);
		for (const auto& vc : ctx.preset->fillerClouds) {
			const float vDot = gen_model::skybox::noise::clamp01(gen_model::gen_types::dot(dir, vc.dir));
			const float vW = std::pow(vDot, vc.power) * cloudTex;
			const float vcLum = gen_model::skybox::noise::lumaColor(vc.col);
			const auto blended = gen_model::skybox::noise::addColor(
				gen_model::skybox::noise::mulColor(vc.col, 1.0f - wSum),
				gen_model::skybox::noise::addColor(
					gen_model::skybox::noise::mulColor(ctx.dt0Unit, vcLum * wD0),
					gen_model::skybox::noise::mulColor(ctx.dt1Unit, vcLum * wD1)
				)
			);
			scatter = gen_model::skybox::noise::addColor(scatter, gen_model::skybox::noise::mulColor(blended, vW));
		}
		return scatter;
	}

	gen_model::skybox::noise::Color3 evalPixel(gen_model::gen_types::Point3 dir, const PrecomputedPreset& ctx) {
		const auto& p = *ctx.preset;
		const std::uint32_t s = ctx.baseSeed;
		const DustSample dg = evalDustGeometry(dir, ctx);
		const float absLat = std::abs(gen_model::gen_types::dot(dir, ctx.galBasis.n));
		const float broad = gen_model::skybox::noise::fbm3(dg.q.x * 1.75f, dg.q.y * 1.75f, dg.q.z * 1.75f, s + 211U, 5);
		const float puffA = gen_model::skybox::noise::billowFbm3(dir.x * 2.75f + 4.3f, dir.y * 2.75f - 2.1f, dir.z * 2.75f + 1.7f, s + 313U, 5);
		const float puffB = gen_model::skybox::noise::billowFbm3(dir.x * 3.85f - 2.6f, dir.y * 3.85f + 3.4f, dir.z * 3.85f - 0.8f, s + 353U, 4);
		const float wisps = gen_model::skybox::noise::clamp01(
			gen_model::skybox::noise::smoothstep(0.22f, 0.78f, puffA) * (0.45f + 0.75f * gen_model::skybox::noise::smoothstep(0.18f, 0.82f, puffB))
		);
		const float fine = gen_model::skybox::noise::clamp01(dg.smoke * (0.55f + 0.65f * puffB));
		const float midBreakup = gen_model::skybox::noise::billowFbm3(dir.x * 13.5f + 1.9f, dir.y * 13.5f - 3.4f, dir.z * 13.5f + 2.6f, s + 743U, 4, 2.12f, 0.52f);
		const float drift1 = gen_model::skybox::noise::smoothstep(0.38f, 0.72f, gen_model::skybox::noise::fbm3(dir.x * 1.45f - 2.9f, dir.y * 1.45f + 1.6f, dir.z * 1.45f + 3.2f, s + 811U, 3));
		const float drift2 = gen_model::skybox::noise::smoothstep(0.40f, 0.74f, gen_model::skybox::noise::fbm3(dir.x * 1.65f + 2.1f, dir.y * 1.65f - 3.1f, dir.z * 1.65f - 1.5f, s + 863U, 3));
		const float bandWarp = (broad - 0.5f) * p.bandWarp;
		const float bw = (absLat + bandWarp * 0.35f) / p.bandWidthWide;
		const float bc = (absLat + bandWarp * 0.18f) / p.bandWidthCore;
		const float dotAmber = gen_model::skybox::noise::clamp01(gen_model::gen_types::dot(dir, ctx.amberDir));
		const float dotTeal = gen_model::skybox::noise::clamp01(gen_model::gen_types::dot(dir, ctx.tealDir));
		const float dotVoid = gen_model::skybox::noise::clamp01(gen_model::gen_types::dot(dir, ctx.voidDir));
		const FieldFactors f{
			broad, wisps, fine, std::exp(-bw * bw), std::exp(-bc * bc),
			std::pow(dotAmber, p.amberPower), std::pow(dotAmber, p.amberTightPower),
			std::pow(dotTeal, p.tealPower), dotAmber, dotTeal,
			1.0f - p.voidDepth * std::pow(dotVoid, 2.2f), dg.dustSoft
		};
		auto rgb = gen_model::skybox::noise::addColor(
			gen_model::skybox::noise::addColor(p.voidMid, gen_model::skybox::noise::mulColor(p.poleUpTint, gen_model::skybox::noise::smoothstep(-0.15f, 0.75f, dir.y))),
			gen_model::skybox::noise::mulColor(p.poleDnTint, gen_model::skybox::noise::smoothstep(0.15f, -0.75f, dir.y))
		);
		rgb = gen_model::skybox::noise::addColor(rgb, evalArchetypeNebula(p, f));
		rgb = gen_model::skybox::noise::addColor(rgb, evalLobesAndPockets(dir, ctx, dg, broad, wisps));
		rgb = applyDustAndRim(rgb, dir, ctx, dg, f, absLat, broad, 0.72f + 0.56f * midBreakup, drift2);
		const auto scatter = evalFillerScatter(dir, ctx, dg, broad, wisps, puffB, midBreakup, drift1, drift2);
		rgb = {std::sqrt(rgb.r * rgb.r + scatter.r * scatter.r), std::sqrt(rgb.g * rgb.g + scatter.g * scatter.g), std::sqrt(rgb.b * rgb.b + scatter.b * scatter.b)};
		for (std::size_t gi = 0; gi < p.galaxies.size(); ++gi) {
			rgb = gen_model::skybox::noise::addColor(rgb, gen_model::skybox::evalSpiralGalaxyPixel(dir, p.galaxies[gi], ctx.galaxyBases[gi], wisps, fine, midBreakup));
		}
		if (!p.supernova.has_value()) {
			return rgb;
		}
		const float snRim = gen_model::skybox::noise::ridgedFbm3(dir.x * 5.2f + 0.7f, dir.y * 5.2f - 0.5f, dir.z * 5.2f + 1.1f, s + 997U, 4, 2.14f, 0.52f);
		return gen_model::skybox::noise::addColor(
			rgb, gen_model::skybox::evalSupernovaRemnantPixel(dir, *p.supernova, broad, wisps, gen_model::skybox::noise::clamp01(0.32f * snRim + 0.68f * fine))
		);
	}

	float evalStarDustTau(gen_model::gen_types::Point3 dir, const PrecomputedPreset& ctx) {
		const auto& p = *ctx.preset;
		const DustSample dg = evalDustGeometry(dir, ctx);
		const float absLat = std::abs(gen_model::gen_types::dot(dir, ctx.galBasis.n));
		const float amberLobe = std::pow(gen_model::skybox::noise::clamp01(gen_model::gen_types::dot(dir, ctx.amberDir)), p.amberPower);
		const float tealLobe = std::pow(gen_model::skybox::noise::clamp01(gen_model::gen_types::dot(dir, ctx.tealDir)), p.tealPower);
		const float db = (absLat + (dg.dustLong - 0.5f) * 0.22f) / p.dustWidth;
		const float dustBelt = (p.archetype == gen_model::skybox::Archetype::MilkyWay)
			? std::exp(-db * db)
			: (0.35f + 0.65f * amberLobe);
		const float dustStruct = gen_model::skybox::noise::smoothstep(p.dustThresh, 0.86f, dg.dustField);
		const float dustDensity = dustBelt * dustStruct * (0.45f + 0.90f * (amberLobe + 0.50f * tealLobe));
		const float archScale = (p.archetype == gen_model::skybox::Archetype::MilkyWay) ? 1.0f : 0.70f;
		return dustDensity * p.dustStrength * archScale;
	}

	gen_model::skybox::noise::Color3 blackbodyTint(gen_model::skybox::noise::SeedRng& rng) {
		const float t = rng.uniformFloat(0.0f, 1.0f);
		if (t < 0.30f) {
			return gen_model::skybox::noise::mixColor({0.62f, 0.78f, 1.00f}, {0.84f, 0.91f, 1.00f}, t / 0.30f);
		}
		if (t < 0.65f) {
			return gen_model::skybox::noise::mixColor({0.84f, 0.91f, 1.00f}, {1.00f, 0.98f, 0.94f}, (t - 0.30f) / 0.35f);
		}
		if (t < 0.88f) {
			return gen_model::skybox::noise::mixColor({1.00f, 0.98f, 0.94f}, {1.00f, 0.86f, 0.68f}, (t - 0.65f) / 0.23f);
		}
		return gen_model::skybox::noise::mixColor({1.00f, 0.86f, 0.68f}, {1.00f, 0.72f, 0.48f}, (t - 0.88f) / 0.12f);
	}

	gen_model::skybox::noise::Color3 applyExtinction(gen_model::skybox::noise::Color3 col, float tauEff) {
		return {
			col.r * std::exp(-0.55f * tauEff),
			col.g * std::exp(-0.95f * tauEff),
			col.b * std::exp(-1.55f * tauEff)
		};
	}

	void splatLocalGaussian(
		std::vector<gen_model::skybox::noise::Color3>& canvas,
		std::vector<gen_model::skybox::noise::Color3>* glow,
		int width,
		int height,
		float cx,
		float cy,
		float cosLat,
		float sigmaPx,
		float bright,
		gen_model::skybox::noise::Color3 color
	) {
		const int iy0 = static_cast<int>(std::llround(cy));
		const int ix0 = static_cast<int>(std::llround(cx));
		if (iy0 < 0 || iy0 >= height) {
			return;
		}
		const int radY = std::max(1, static_cast<int>(std::ceil(sigmaPx * 2.8f)));
		const int radX = std::max(1, static_cast<int>(std::ceil((sigmaPx / cosLat) * 2.8f)));
		const int yStart = std::max(0, iy0 - radY);
		const int yEnd = std::min(height, iy0 + radY + 1);
		const float inv2s2 = 0.5f / (sigmaPx * sigmaPx);
		for (int y = yStart; y < yEnd; ++y) {
			const float dyP = static_cast<float>(y) - cy;
			const std::size_t rowOff = static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
			for (int xRaw = ix0 - radX; xRaw <= ix0 + radX; ++xRaw) {
				const float dxP = (static_cast<float>(xRaw) - cx) * cosLat;
				const float g = std::exp(-inv2s2 * (dyP * dyP + dxP * dxP)) * bright;
				const std::size_t idx = rowOff + static_cast<std::size_t>(wrapCol(xRaw, width));
				const auto patch = gen_model::skybox::noise::mulColor(color, g);
				canvas[idx] = gen_model::skybox::noise::addColor(canvas[idx], patch);
				if (glow != nullptr) {
					(*glow)[idx] = gen_model::skybox::noise::addColor((*glow)[idx], patch);
				}
			}
		}
	}

	void splatAngularStar(
		std::vector<gen_model::skybox::noise::Color3>& canvas,
		std::vector<gen_model::skybox::noise::Color3>* glow,
		int width,
		int height,
		gen_model::gen_types::Point3 dir,
		float sigmaAng,
		float bright,
		gen_model::skybox::noise::Color3 color
	) {
		const float pi = std::numbers::pi_v<float>;
		const float twoPi = 2.0f * pi;
		const float radAngUnit = pi / static_cast<float>(height);
		const float cx = (0.5f - std::atan2(dir.z, dir.x) / twoPi) * static_cast<float>(width) - 0.5f;
		const float cy = (0.5f - std::asin(std::clamp(dir.y, -1.0f, 1.0f)) / pi) * static_cast<float>(height) - 0.5f;
		const int iy0 = static_cast<int>(std::llround(cy));
		const int ix0 = static_cast<int>(std::llround(cx));
		if (iy0 < 0 || iy0 >= height) {
			return;
		}
		const float cosLat = std::max(std::sqrt(std::max(0.0f, 1.0f - dir.y * dir.y)), 1e-4f);
		const float maxAng = sigmaAng * 3.0f;
		const int radY = std::max(1, static_cast<int>(std::ceil(maxAng / radAngUnit)));
		const int halfLon = (cosLat < 0.08f || maxAng >= cosLat * pi)
			? (width / 2)
			: std::min(width / 2, std::max(1, static_cast<int>(std::ceil((maxAng / cosLat) / twoPi * static_cast<float>(width)))));
		const int yStart = std::max(0, iy0 - radY);
		const int yEnd = std::min(height, iy0 + radY + 1);
		const float inv2s2 = 0.5f / (sigmaAng * sigmaAng);
		for (int y = yStart; y < yEnd; ++y) {
			const float latP = (0.5f - (static_cast<float>(y) + 0.5f) / static_cast<float>(height)) * pi;
			const float cl = std::cos(latP);
			const float sl = std::sin(latP);
			const std::size_t rowOff = static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
			for (int xRaw = ix0 - halfLon; xRaw <= ix0 + halfLon; ++xRaw) {
				const int xw = wrapCol(xRaw, width);
				const float lonP = (0.5f - (static_cast<float>(xw) + 0.5f) / static_cast<float>(width)) * twoPi;
				const float dotP = std::clamp(cl * std::cos(lonP) * dir.x + sl * dir.y + cl * std::sin(lonP) * dir.z, -1.0f, 1.0f);
				const float ang2 = std::max(0.0f, 2.0f * (1.0f - dotP));
				const float g = std::exp(-inv2s2 * ang2) * bright;
				const auto patch = gen_model::skybox::noise::mulColor(color, g);
				const std::size_t idx = rowOff + static_cast<std::size_t>(xw);
				canvas[idx] = gen_model::skybox::noise::addColor(canvas[idx], patch);
				if (glow != nullptr) {
					(*glow)[idx] = gen_model::skybox::noise::addColor((*glow)[idx], patch);
				}
			}
		}
	}

	std::vector<ClusterAnchor> pickNebulaClusterAnchors(
		gen_model::skybox::noise::SeedRng& rng,
		const PrecomputedPreset& ctx,
		int count
	) {
		const auto& p = *ctx.preset;
		const auto clampTint = [](gen_model::skybox::noise::Color3 c) {
			return gen_model::skybox::noise::Color3{
				std::clamp(c.r, 0.25f, 1.0f), std::clamp(c.g, 0.25f, 1.0f), std::clamp(c.b, 0.25f, 1.0f)
			};
		};
		const auto warmTint = gen_model::skybox::noise::normalizeVec({std::max(p.goldCoreCol.r, 0.15f), std::max(p.goldCoreCol.g, 0.15f), std::max(p.goldCoreCol.b, 0.15f)});
		const auto coolTint = gen_model::skybox::noise::normalizeVec({std::max(p.cyanFilament.r, 0.15f), std::max(p.cyanFilament.g, 0.15f), std::max(p.cyanFilament.b, 0.15f)});
		struct Source {
			gen_model::gen_types::Point3 dir{};
			gen_model::skybox::noise::Color3 tint{};
			float spread = 0.45f;
		};
		std::vector<Source> sources = {
			{ctx.amberDir, gen_model::skybox::noise::mixColor({1.0f, 0.94f, 0.88f}, {warmTint.x, warmTint.y, warmTint.z}, 0.55f), 0.42f},
			{ctx.tealDir, gen_model::skybox::noise::mixColor({0.84f, 0.92f, 1.00f}, {coolTint.x, coolTint.y, coolTint.z}, 0.55f), 0.50f},
			{ctx.secDir, gen_model::skybox::noise::mixColor({0.86f, 0.90f, 1.00f}, p.secCol, 0.50f), 0.46f}
		};
		for (const auto& lobe : p.extraLobes) {
			const float maxC = std::max({lobe.col.r, lobe.col.g, lobe.col.b, 1e-4f});
			const gen_model::skybox::noise::Color3 lNorm{lobe.col.r / maxC, lobe.col.g / maxC, lobe.col.b / maxC};
			sources.push_back({lobe.dir, gen_model::skybox::noise::addColor(gen_model::skybox::noise::mulColor(lNorm, 0.42f), {0.58f, 0.58f, 0.58f}), 0.48f});
		}
		const float bhCut = std::cos(0.05f);
		const int biasedCount = static_cast<int>(static_cast<float>(count) * 0.72f);
		std::vector<ClusterAnchor> anchors;
		anchors.reserve(static_cast<std::size_t>(count));
		for (int i = 0; i < count; ++i) {
			gen_model::gen_types::Point3 cDir{};
			gen_model::skybox::noise::Color3 srcTint{};
			if (i < biasedCount) {
				const auto& src = sources[static_cast<std::size_t>(rng.uniformInt(0, static_cast<int>(sources.size())))];
				cDir = gen_model::skybox::noise::normalizeVec(src.dir + gen_model::skybox::noise::randomUnitVec(rng) * rng.uniformFloat(0.08f, src.spread));
				srcTint = src.tint;
			} else {
				const float cPhi = rng.uniformFloat(0.0f, 2.0f * std::numbers::pi_v<float>);
				const float cLat = std::clamp(rng.normalFloat(0.0f, 0.28f), -0.82f, 0.82f);
				cDir = gen_model::skybox::noise::normalizeVec(
					(ctx.galBasis.u * std::cos(cPhi) + ctx.galBasis.v * std::sin(cPhi)) * std::cos(cLat) + ctx.galBasis.n * std::sin(cLat)
				);
				srcTint = gen_model::skybox::noise::mixColor({0.86f, 0.90f, 1.00f}, {coolTint.x, coolTint.y, coolTint.z}, 0.45f);
			}
			if (p.blackHole.has_value() && gen_model::gen_types::dot(cDir, p.blackHole->dir) > bhCut) {
				continue;
			}
			anchors.push_back({cDir, clampTint(srcTint)});
		}
		return anchors;
	}

	void splatClusterMembers(
		std::vector<gen_model::skybox::noise::Color3>& canvas,
		std::vector<gen_model::skybox::noise::Color3>& glow,
		int width,
		int height,
		const PrecomputedPreset& ctx,
		const ClusterAnchor& anchor,
		gen_model::skybox::noise::SeedRng& rng
	) {
		const float pi = std::numbers::pi_v<float>;
		const float twoPi = 2.0f * pi;
		const auto basis = gen_model::skybox::noise::makeBasis(anchor.dir);
		const float roll = rng.uniformFloat(0.0f, twoPi);
		const auto tu = basis.u * std::cos(roll) + basis.v * std::sin(roll);
		const auto tv = basis.u * -std::sin(roll) + basis.v * std::cos(roll);
		const int memberCount = rng.uniformInt(45, 130);
		const float cRad = rng.uniformFloat(0.020f, 0.062f);
		const float cAspect = rng.uniformFloat(0.45f, 0.95f);
		for (int m = 0; m < memberCount; ++m) {
			const float ox = rng.normalFloat(0.0f, cRad);
			const float oy = rng.normalFloat(0.0f, cRad * cAspect);
			const auto dir = gen_model::skybox::noise::normalizeVec(anchor.dir + tu * ox + tv * oy);
			const float cosLat = std::max(std::sqrt(std::max(0.0f, 1.0f - dir.y * dir.y)), 1e-4f);
			if (cosLat <= 0.20f) {
				continue;
			}
			const auto baseCol = gen_model::skybox::noise::mixColor(anchor.tint, blackbodyTint(rng), 0.52f);
			const float tau = evalStarDustTau(dir, ctx) * 0.42f;
			const float mag = rng.uniformFloat(0.0f, 1.0f);
			const float bright = 0.28f + 4.2f * std::pow(mag, 3.6f);
			const float cx = (0.5f - std::atan2(dir.z, dir.x) / twoPi) * static_cast<float>(width) - 0.5f;
			const float cy = (0.5f - std::asin(std::clamp(dir.y, -1.0f, 1.0f)) / pi) * static_cast<float>(height) - 0.5f;
			splatLocalGaussian(canvas, &glow, width, height, cx, cy, cosLat, 0.36f, bright, applyExtinction(baseCol, tau));
		}
	}

	void splatNebulaClusters(
		std::vector<gen_model::skybox::noise::Color3>& canvas,
		std::vector<gen_model::skybox::noise::Color3>& glow,
		int width,
		int height,
		const PrecomputedPreset& ctx,
		gen_model::skybox::noise::SeedRng& rng
	) {
		const auto anchors = pickNebulaClusterAnchors(rng, ctx, 48);
		for (const auto& anchor : anchors) {
			splatClusterMembers(canvas, glow, width, height, ctx, anchor, rng);
		}
	}

	gen_model::skybox::noise::Color3 blurPixelHorizontal(
		const std::vector<gen_model::skybox::noise::Color3>& src,
		std::size_t rowOff,
		int width,
		int x,
		int radius,
		const std::vector<float>& kernel
	) {
		gen_model::skybox::noise::Color3 acc{};
		for (int k = -radius; k <= radius; ++k) {
			const auto c = src[rowOff + static_cast<std::size_t>(wrapCol(x + k, width))];
			acc = gen_model::skybox::noise::addColor(acc, gen_model::skybox::noise::mulColor(c, kernel[static_cast<std::size_t>(k + radius)]));
		}
		return acc;
	}

	gen_model::skybox::noise::Color3 blurPixelVertical(
		const std::vector<gen_model::skybox::noise::Color3>& src,
		int width,
		int height,
		int x,
		int y,
		int radius,
		const std::vector<float>& kernel
	) {
		gen_model::skybox::noise::Color3 acc{};
		for (int k = -radius; k <= radius; ++k) {
			const int yy = std::clamp(y + k, 0, height - 1);
			const auto c = src[static_cast<std::size_t>(yy) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
			acc = gen_model::skybox::noise::addColor(acc, gen_model::skybox::noise::mulColor(c, kernel[static_cast<std::size_t>(k + radius)]));
		}
		return acc;
	}

	std::vector<gen_model::skybox::noise::Color3> gaussianBlurPeriodic(
		const std::vector<gen_model::skybox::noise::Color3>& src,
		int width,
		int height,
		float sigma
	) {
		const int radius = std::max(1, static_cast<int>(std::ceil(sigma * 3.0f)));
		std::vector<float> kernel(static_cast<std::size_t>(radius * 2 + 1));
		float kSum = 0.0f;
		const float inv2s2 = 0.5f / std::max(sigma * sigma, 1e-6f);
		for (int i = -radius; i <= radius; ++i) {
			const float w = std::exp(-static_cast<float>(i * i) * inv2s2);
			kernel[static_cast<std::size_t>(i + radius)] = w;
			kSum += w;
		}
		for (float& w : kernel) {
			w /= kSum;
		}
		std::vector<gen_model::skybox::noise::Color3> temp(src.size());
		std::vector<gen_model::skybox::noise::Color3> out(src.size());
		for (int y = 0; y < height; ++y) {
			const std::size_t rowOff = static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
			for (int x = 0; x < width; ++x) {
				temp[rowOff + static_cast<std::size_t>(x)] = blurPixelHorizontal(src, rowOff, width, x, radius, kernel);
			}
		}
		for (int y = 0; y < height; ++y) {
			const std::size_t rowOff = static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
			for (int x = 0; x < width; ++x) {
				out[rowOff + static_cast<std::size_t>(x)] = blurPixelVertical(temp, width, height, x, y, radius, kernel);
			}
		}
		return out;
	}

	gen_model::skybox::noise::Color3 sampleBox4x(
		const std::vector<gen_model::skybox::noise::Color3>& src,
		int width,
		int height,
		int sx,
		int sy
	) {
		gen_model::skybox::noise::Color3 sum{};
		for (int dy = 0; dy < 4; ++dy) {
			const int y = std::min(height - 1, sy * 4 + dy);
			for (int dx = 0; dx < 4; ++dx) {
				const int x = std::min(width - 1, sx * 4 + dx);
				sum = gen_model::skybox::noise::addColor(sum, src[static_cast<std::size_t>(y * width + x)]);
			}
		}
		return gen_model::skybox::noise::mulColor(sum, 1.0f / 16.0f);
	}

	void upsampleAddBloom(
		std::vector<gen_model::skybox::noise::Color3>& canvas,
		const std::vector<gen_model::skybox::noise::Color3>& bloomS,
		int width,
		int height,
		int sw,
		int sh
	) {
		for (int y = 0; y < height; ++y) {
			const float py = std::clamp((static_cast<float>(y) + 0.5f) * 0.25f - 0.5f, 0.0f, static_cast<float>(sh - 1));
			const int y0 = static_cast<int>(std::floor(py));
			const int y1 = std::min(sh - 1, y0 + 1);
			const float fy = py - static_cast<float>(y0);
			const std::size_t rowOff = static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
			for (int x = 0; x < width; ++x) {
				const float px = (static_cast<float>(x) + 0.5f) * 0.25f - 0.5f;
				const int x0 = static_cast<int>(std::floor(px));
				const int x0w = wrapCol(x0, sw);
				const int x1w = wrapCol(x0 + 1, sw);
				const float fx = px - static_cast<float>(x0);
				const auto top = gen_model::skybox::noise::mixColor(bloomS[static_cast<std::size_t>(y0 * sw + x0w)], bloomS[static_cast<std::size_t>(y0 * sw + x1w)], fx);
				const auto bot = gen_model::skybox::noise::mixColor(bloomS[static_cast<std::size_t>(y1 * sw + x0w)], bloomS[static_cast<std::size_t>(y1 * sw + x1w)], fx);
				const auto b = gen_model::skybox::noise::mulColor(gen_model::skybox::noise::mixColor(top, bot, fy), 0.26f);
				canvas[rowOff + static_cast<std::size_t>(x)] = gen_model::skybox::noise::addColor(canvas[rowOff + static_cast<std::size_t>(x)], b);
			}
		}
	}

	void applyPeriodicStarBloom(
		std::vector<gen_model::skybox::noise::Color3>& canvas,
		const std::vector<gen_model::skybox::noise::Color3>& starGlow,
		int width,
		int height
	) {
		const int sw = std::max(1, width / 4);
		const int sh = std::max(1, height / 4);
		std::vector<gen_model::skybox::noise::Color3> small(static_cast<std::size_t>(sw * sh));
		for (int sy = 0; sy < sh; ++sy) {
			for (int sx = 0; sx < sw; ++sx) {
				small[static_cast<std::size_t>(sy * sw + sx)] = sampleBox4x(starGlow, width, height, sx, sy);
			}
		}
		const float resScale = static_cast<float>(width) / 2048.0f;
		const auto tight = gaussianBlurPeriodic(small, sw, sh, std::max(0.5f, 1.05f * resScale));
		const auto broad = gaussianBlurPeriodic(small, sw, sh, std::max(0.8f, 3.85f * resScale));
		std::vector<gen_model::skybox::noise::Color3> bloomS(small.size());
		for (std::size_t i = 0; i < small.size(); ++i) {
			bloomS[i] = gen_model::skybox::noise::addColor(
				gen_model::skybox::noise::mulColor(tight[i], 0.85f),
				gen_model::skybox::noise::mulColor(broad[i], 0.65f)
			);
		}
		upsampleAddBloom(canvas, bloomS, width, height, sw, sh);
	}

	void splatBeacon(
		std::vector<gen_model::skybox::noise::Color3>& canvas,
		int width,
		int height,
		gen_model::gen_types::Point3 dir,
		gen_model::skybox::noise::Color3 haloCol,
		float amp,
		gen_model::skybox::noise::SeedRng& rng,
		bool isHero
	) {
		const gen_model::skybox::noise::Color3 hc{std::clamp(haloCol.r, 0.15f, 1.0f), std::clamp(haloCol.g, 0.15f, 1.0f), std::clamp(haloCol.b, 0.15f, 1.0f)};
		const auto coreCol = gen_model::skybox::noise::mixColor(hc, {1.0f, 0.98f, 0.96f}, 0.35f);
		const float radK = isHero ? 1.15f : 1.0f;
		const float sCore = rng.uniformFloat(0.00060f, 0.00085f) * radK;
		const float sInner = rng.uniformFloat(0.0056f, 0.0082f) * radK;
		const float sOuter = rng.uniformFloat(0.015f, 0.024f) * radK;
		const float maxAng = sOuter * 3.6f;
		const float pi = std::numbers::pi_v<float>;
		const float twoPi = 2.0f * pi;
		const float pxC = (0.5f - std::atan2(dir.z, dir.x) / twoPi) * static_cast<float>(width) - 0.5f;
		const float pyC = (0.5f - std::asin(std::clamp(dir.y, -1.0f, 1.0f)) / pi) * static_cast<float>(height) - 0.5f;
		const int iy0 = static_cast<int>(std::llround(pyC));
		const int ix0 = static_cast<int>(std::llround(pxC));
		const int radY = std::max(2, static_cast<int>(std::ceil(maxAng / (pi / static_cast<float>(height)))));
		const float cosLat = std::max(std::sqrt(std::max(0.0f, 1.0f - dir.y * dir.y)), 1e-4f);
		const int halfLon = (cosLat < 0.08f || maxAng >= cosLat * pi)
			? (width / 2)
			: std::min(width / 2, std::max(2, static_cast<int>(std::ceil((maxAng / cosLat) / twoPi * static_cast<float>(width)))));
		const int yStart = std::max(0, iy0 - radY);
		const int yEnd = std::min(height, iy0 + radY + 1);
		for (int y = yStart; y < yEnd; ++y) {
			const float latP = (0.5f - (static_cast<float>(y) + 0.5f) / static_cast<float>(height)) * pi;
			const float cl = std::cos(latP);
			const float sl = std::sin(latP);
			const std::size_t rowOff = static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
			for (int xRaw = ix0 - halfLon; xRaw <= ix0 + halfLon; ++xRaw) {
				const int xw = wrapCol(xRaw, width);
				const float lonP = (0.5f - (static_cast<float>(xw) + 0.5f) / static_cast<float>(width)) * twoPi;
				const float dotP = std::clamp(cl * std::cos(lonP) * dir.x + sl * dir.y + cl * std::sin(lonP) * dir.z, -1.0f, 1.0f);
				const float theta = std::sqrt(std::max(0.0f, 2.0f * (1.0f - dotP)));
				const float coreW = std::exp(-0.5f * (theta / sCore) * (theta / sCore)) * (1.45f * amp);
				const float haloW = std::exp(-theta / sInner) * (0.58f * amp) + std::exp(-theta / sOuter) * (0.16f * amp);
				const std::size_t idx = rowOff + static_cast<std::size_t>(xw);
				canvas[idx] = gen_model::skybox::noise::addColor(
					canvas[idx],
					gen_model::skybox::noise::addColor(
						gen_model::skybox::noise::mulColor(coreCol, coreW),
						gen_model::skybox::noise::mulColor(hc, haloW)
					)
				);
			}
		}
	}

	gen_model::gen_types::Point3 sampleStarDirection(
		gen_model::skybox::noise::SeedRng& rng,
		const PrecomputedPreset& ctx,
		bool inBand
	) {
		if (!inBand) {
			return gen_model::skybox::noise::randomUnitVec(rng);
		}
		const float phi = rng.uniformFloat(0.0f, 2.0f * std::numbers::pi_v<float>);
		const float lat = std::clamp(rng.normalFloat(0.0f, 0.16f), -0.9f, 0.9f);
		return gen_model::skybox::noise::normalizeVec(
			(ctx.galBasis.u * std::cos(phi) + ctx.galBasis.v * std::sin(phi)) * std::cos(lat) + ctx.galBasis.n * std::sin(lat)
		);
	}

	void splatStarTier(
		std::vector<gen_model::skybox::noise::Color3>& canvas,
		std::vector<gen_model::skybox::noise::Color3>& starGlow,
		int width,
		int height,
		const PrecomputedPreset& ctx,
		gen_model::skybox::noise::SeedRng& rng,
		const StarTier& tier
	) {
		const float pi = std::numbers::pi_v<float>;
		const float twoPi = 2.0f * pi;
		const float sigmaAng = tier.sigmaPx * (pi / static_cast<float>(height));
		const int nBand = static_cast<int>(static_cast<float>(tier.count) * tier.galBias);
		const int nUni = tier.count - nBand;
		std::vector<gen_model::skybox::noise::Color3>* glowPtr = tier.addGlow ? &starGlow : nullptr;
		for (int i = 0; i < tier.count; ++i) {
			const auto dir = sampleStarDirection(rng, ctx, i >= nUni);
			const auto col = applyExtinction(blackbodyTint(rng), evalStarDustTau(dir, ctx) * tier.dustDepth);
			const float mag = rng.uniformFloat(0.0f, 1.0f);
			const float heroDot = gen_model::skybox::noise::clamp01(gen_model::gen_types::dot(dir, ctx.amberDir));
			const float bright = (tier.bMin + (tier.bMax - tier.bMin) * std::pow(mag, 4.3f)) * (0.85f + 0.35f * std::pow(heroDot, 3.0f));
			const float cosLat = std::max(std::sqrt(std::max(0.0f, 1.0f - dir.y * dir.y)), 1e-4f);
			if (cosLat <= 0.22f) {
				splatAngularStar(canvas, glowPtr, width, height, dir, sigmaAng, bright, col);
				continue;
			}
			const float cx = (0.5f - std::atan2(dir.z, dir.x) / twoPi) * static_cast<float>(width) - 0.5f;
			const float cy = (0.5f - std::asin(std::clamp(dir.y, -1.0f, 1.0f)) / pi) * static_cast<float>(height) - 0.5f;
			splatLocalGaussian(canvas, glowPtr, width, height, cx, cy, cosLat, tier.sigmaPx, bright, col);
		}
	}

	bool isBeaconWellSpaced(
		gen_model::gen_types::Point3 candidate,
		const std::vector<gen_model::gen_types::Point3>& chosen,
		float minSepCos
	) {
		for (const auto& prev : chosen) {
			if (gen_model::gen_types::dot(candidate, prev) > minSepCos) {
				return false;
			}
		}
		return true;
	}

	void splatNebulaBeacons(
		std::vector<gen_model::skybox::noise::Color3>& canvas,
		int width,
		int height,
		const PrecomputedPreset& ctx,
		gen_model::skybox::noise::SeedRng& rng
	) {
		const auto beaconAnchors = pickNebulaClusterAnchors(rng, ctx, 24);
		std::vector<gen_model::gen_types::Point3> chosen;
		const float minSepCos = std::cos(0.32f);
		int placed = 0;
		for (const auto& anchor : beaconAnchors) {
			if (placed >= 12) {
				return;
			}
			if (!isBeaconWellSpaced(anchor.dir, chosen, minSepCos)) {
				continue;
			}
			chosen.push_back(anchor.dir);
			const bool isHero = placed < 4;
			const float amp = isHero ? rng.uniformFloat(0.95f, 1.30f) : rng.uniformFloat(0.55f, 0.80f);
			splatBeacon(canvas, width, height, anchor.dir, anchor.tint, amp, rng, isHero);
			++placed;
		}
	}

	void splatStars(
		std::vector<gen_model::skybox::noise::Color3>& canvas,
		int width,
		int height,
		const PrecomputedPreset& ctx
	) {
		const auto& p = *ctx.preset;
		gen_model::skybox::noise::SeedRng rng(static_cast<std::uint64_t>(p.seed) + 9001ULL);
		std::vector<gen_model::skybox::noise::Color3> starGlow(canvas.size());
		splatNebulaClusters(canvas, starGlow, width, height, ctx, rng);
		const std::array<StarTier, 3> tiers = {{
			{p.starsDust, 0.62f, 0.34f, 0.18f, 1.10f, 1.00f, false},
			{p.starsMid, 0.42f, 0.38f, 1.40f, 4.20f, 0.55f, false},
			{p.starsBright, 0.25f, 0.44f, 4.50f, 12.00f, 0.15f, true}
		}};
		for (const auto& tier : tiers) {
			splatStarTier(canvas, starGlow, width, height, ctx, rng, tier);
		}
		applyPeriodicStarBloom(canvas, starGlow, width, height);
		splatNebulaBeacons(canvas, width, height, ctx, rng);
	}

	std::uint8_t tonemapChannel(float value, float luma, float saturation, float contrast, float dither) {
		const float sat = std::clamp(luma + (value - luma) * saturation, 0.0f, 1.0f);
		const float contrasted = std::pow(sat, contrast);
		const float srgb = std::pow(std::clamp(contrasted, 0.0f, 1.0f), 1.0f / 2.2f);
		const float curved = srgb * srgb;
		return static_cast<std::uint8_t>(std::clamp((curved + dither) * 255.0f + 0.5f, 0.0f, 255.0f));
	}

	void appendSphereRingTriangles(gen_model::gen_types::MeshData& mesh, int ring, int rings, int sectors) {
		const int stride = sectors + 1;
		for (int s = 0; s < sectors; ++s) {
			const int i0 = ring * stride + s;
			const int i1 = i0 + 1;
			const int i2 = (ring + 1) * stride + s;
			const int i3 = i2 + 1;
			if (ring > 0) {
				mesh.triangles.push_back({{i0, i1, i2}, {i0, i1, i2}, {i0, i1, i2}});
			}
			if (ring < rings - 1) {
				mesh.triangles.push_back({{i1, i3, i2}, {i1, i3, i2}, {i1, i3, i2}});
			}
		}
	}

	void tonemapRow(
		const std::vector<gen_model::skybox::noise::Color3>& linear,
		std::vector<std::uint8_t>& out,
		int width,
		int y,
		float exposure,
		float contrast,
		float saturation
	) {
		gen_model::skybox::noise::SeedRng rowRng(1337ULL + static_cast<std::uint64_t>(y) * 1000003ULL);
		const std::size_t rowOff = static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
		for (int x = 0; x < width; ++x) {
			const auto src = linear[rowOff + static_cast<std::size_t>(x)];
			const float rx = std::max(src.r * exposure, 0.0f);
			const float gx = std::max(src.g * exposure, 0.0f);
			const float bx = std::max(src.b * exposure, 0.0f);
			const float rm = gen_model::skybox::noise::clamp01((rx * (2.51f * rx + 0.03f)) / (rx * (2.43f * rx + 0.59f) + 0.14f));
			const float gm = gen_model::skybox::noise::clamp01((gx * (2.51f * gx + 0.03f)) / (gx * (2.43f * gx + 0.59f) + 0.14f));
			const float bm = gen_model::skybox::noise::clamp01((bx * (2.51f * bx + 0.03f)) / (bx * (2.43f * bx + 0.59f) + 0.14f));
			const float luma = 0.2126f * rm + 0.7152f * gm + 0.0722f * bm;
			const float dr = static_cast<float>(rowRng.uniform01() - rowRng.uniform01()) * (0.5f / 255.0f);
			const float dg = static_cast<float>(rowRng.uniform01() - rowRng.uniform01()) * (0.5f / 255.0f);
			const float db = static_cast<float>(rowRng.uniform01() - rowRng.uniform01()) * (0.5f / 255.0f);
			const std::size_t outIdx = (rowOff + static_cast<std::size_t>(x)) * 3U;
			out[outIdx + 0U] = tonemapChannel(rm, luma, saturation, contrast, dr);
			out[outIdx + 1U] = tonemapChannel(gm, luma, saturation, contrast, dg);
			out[outIdx + 2U] = tonemapChannel(bm, luma, saturation, contrast, db);
		}
	}

	void tonemapRows(
		const std::vector<gen_model::skybox::noise::Color3>& linear,
		std::vector<std::uint8_t>& out,
		int width,
		int y0,
		int y1,
		float exposure,
		float contrast,
		float saturation
	) {
		for (int y = y0; y < y1; ++y) {
			tonemapRow(linear, out, width, y, exposure, contrast, saturation);
		}
	}

	float computeSeamDiff(const std::vector<std::uint8_t>& rgbU8, int width, int height) {
		double seamSum = 0.0;
		for (int y = 0; y < height; ++y) {
			const std::size_t left = static_cast<std::size_t>(y * width) * 3U;
			const std::size_t right = static_cast<std::size_t>(y * width + (width - 1)) * 3U;
			for (std::size_t c = 0; c < 3U; ++c) {
				seamSum += std::abs(static_cast<double>(rgbU8[left + c]) - static_cast<double>(rgbU8[right + c]));
			}
		}
		return static_cast<float>(seamSum / static_cast<double>(std::max(1, height * 3)));
	}

	struct SmallAuditGrid {
		int sw = 0;
		int sh = 0;
		std::vector<float> luma;
		std::vector<gen_model::gen_types::Point3> dirs;
		float turnDelta = 0.0f;
	};

	SmallAuditGrid buildSmallAuditGrid(
		const std::vector<std::uint8_t>& rgbU8,
		int width,
		int height,
		gen_model::gen_types::Point3 heroD
	) {
		SmallAuditGrid g{std::max(1, width / 4), std::max(1, height / 4), {}, {}, 0.0f};
		g.luma.resize(static_cast<std::size_t>(g.sw * g.sh));
		g.dirs.resize(static_cast<std::size_t>(g.sw * g.sh));
		std::vector<gen_model::gen_types::Point3> rowDirs;
		std::array<double, 3> frontSum{0.0, 0.0, 0.0}, backSum{0.0, 0.0, 0.0};
		int frontCount = 0, backCount = 0;
		for (int sy = 0; sy < g.sh; ++sy) {
			gen_model::skybox::noise::buildDirGridRow(g.sw, g.sh, sy, rowDirs);
			const int y = std::min(height - 1, sy * 4 + 1);
			for (int sx = 0; sx < g.sw; ++sx) {
				const std::size_t idx = static_cast<std::size_t>(y * width + std::min(width - 1, sx * 4 + 1)) * 3U;
				const float r = static_cast<float>(rgbU8[idx]), gr = static_cast<float>(rgbU8[idx + 1U]), b = static_cast<float>(rgbU8[idx + 2U]);
				const std::size_t sIdx = static_cast<std::size_t>(sy * g.sw + sx);
				g.luma[sIdx] = 0.2126f * r + 0.7152f * gr + 0.0722f * b;
				g.dirs[sIdx] = rowDirs[static_cast<std::size_t>(sx)];
				const float dotH = gen_model::gen_types::dot(g.dirs[sIdx], heroD);
				if (dotH > 0.60f) { frontSum[0] += r; frontSum[1] += gr; frontSum[2] += b; ++frontCount; }
				else if (dotH < -0.60f) { backSum[0] += r; backSum[1] += gr; backSum[2] += b; ++backCount; }
			}
		}
		if (frontCount > 0 && backCount > 0) {
			const float dr = static_cast<float>(frontSum[0] / frontCount - backSum[0] / backCount);
			const float dg = static_cast<float>(frontSum[1] / frontCount - backSum[1] / backCount);
			const float db = static_cast<float>(frontSum[2] / frontCount - backSum[2] / backCount);
			g.turnDelta = std::sqrt(dr * dr + dg * dg + db * db);
		}
		return g;
	}

	float computeBlackspotPct(
		const SmallAuditGrid& g,
		gen_model::gen_types::Point3 heroD,
		const gen_model::skybox::Preset& preset
	) {
		const bool hasBh = preset.blackHole.has_value();
		const auto bhDir = hasBh ? gen_model::skybox::noise::normalizeVec(preset.blackHole->dir) : gen_model::gen_types::Point3{};
		const float bhCut = hasBh ? std::cos(preset.blackHole->shadowRadius * 1.18f) : 2.0f;
		int speckCount = 0;
		for (int sy = 0; sy < g.sh; ++sy) {
			const int ym = wrapCol(sy - 3, g.sh), yp = wrapCol(sy + 3, g.sh);
			for (int sx = 0; sx < g.sw; ++sx) {
				const std::size_t sIdx = static_cast<std::size_t>(sy * g.sw + sx);
				if (gen_model::gen_types::dot(g.dirs[sIdx], heroD) <= 0.55f) continue;
				if (hasBh && gen_model::gen_types::dot(g.dirs[sIdx], bhDir) >= bhCut) continue;
				const float neighAvg = 0.25f * (
					g.luma[static_cast<std::size_t>(ym * g.sw + sx)] + g.luma[static_cast<std::size_t>(yp * g.sw + sx)]
					+ g.luma[static_cast<std::size_t>(sy * g.sw + wrapCol(sx - 3, g.sw))] + g.luma[static_cast<std::size_t>(sy * g.sw + wrapCol(sx + 3, g.sw))]
				);
				if (neighAvg > 55.0f && g.luma[sIdx] < neighAvg * 0.22f) ++speckCount;
			}
		}
		return 100.0f * static_cast<float>(speckCount) / static_cast<float>(std::max(1, g.sw * g.sh));
	}

	void renderNebulaRows(
		std::vector<gen_model::skybox::noise::Color3>& canvas,
		int width,
		int height,
		int yStart,
		int yEnd,
		const PrecomputedPreset& ctx
	) {
		std::vector<gen_model::gen_types::Point3> rowDirs;
		for (int y = yStart; y < yEnd; ++y) {
			gen_model::skybox::noise::buildDirGridRow(width, height, y, rowDirs);
			const std::size_t rowOff = static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
			for (int x = 0; x < width; ++x) {
				canvas[rowOff + static_cast<std::size_t>(x)] = evalPixel(rowDirs[static_cast<std::size_t>(x)], ctx);
			}
		}
	}
}

gen_model::gen_types::MeshData gen_model::skybox::buildUnitSphereMesh(int rings, int sectors) {
	if (rings < 3 || sectors < 3) {
		throw std::invalid_argument("Skybox sphere rings and sectors must be >= 3");
	}
	gen_types::MeshData mesh;
	const std::size_t vertCount = static_cast<std::size_t>(rings + 1) * static_cast<std::size_t>(sectors + 1);
	mesh.positions.reserve(vertCount);
	mesh.texcoords.reserve(vertCount);
	mesh.normals.reserve(vertCount);
	const float pi = std::numbers::pi_v<float>;
	for (int r = 0; r <= rings; ++r) {
		const float v = static_cast<float>(r) / static_cast<float>(rings);
		const float lat = (0.5f - v) * pi;
		const float cosLat = std::cos(lat);
		const float sinLat = std::sin(lat);
		for (int s = 0; s <= sectors; ++s) {
			const float u = static_cast<float>(s) / static_cast<float>(sectors);
			const float lon = (0.5f - u) * 2.0f * pi;
			const float x = cosLat * std::cos(lon);
			const float y = sinLat;
			const float z = cosLat * std::sin(lon);
			mesh.positions.push_back({x, y, z});
			mesh.texcoords.push_back({u, v});
			mesh.normals.push_back({-x, -y, -z});
		}
	}
	for (int r = 0; r < rings; ++r) {
		appendSphereRingTriangles(mesh, r, rings, sectors);
	}
	return mesh;
}

std::vector<std::uint8_t> gen_model::skybox::linearToSrgbU8(
	const std::vector<noise::Color3>& linear,
	int width,
	int height,
	float exposure,
	float contrast,
	float saturation
) {
	std::vector<std::uint8_t> out(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3U);
	const int threadCount = workerThreadCount(height);
	std::vector<std::thread> workers;
	workers.reserve(static_cast<std::size_t>(threadCount));
	const int rowsPer = (height + threadCount - 1) / threadCount;
	for (int t = 0; t < threadCount; ++t) {
		const int y0 = t * rowsPer;
		const int y1 = std::min(height, y0 + rowsPer);
		if (y0 >= y1) continue;
		workers.emplace_back(tonemapRows, std::cref(linear), std::ref(out), width, y0, y1, exposure, contrast, saturation);
	}
	for (auto& worker : workers) {
		worker.join();
	}
	return out;
}

gen_model::skybox::AuditResult gen_model::skybox::auditSkybox(
	const std::vector<std::uint8_t>& rgbU8,
	int width,
	int height,
	const Preset& preset
) {
	double sumR = 0.0, sumG = 0.0, sumB = 0.0;
	const std::size_t pxCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
	for (std::size_t i = 0; i < pxCount; ++i) {
		sumR += static_cast<double>(rgbU8[i * 3U + 0U]);
		sumG += static_cast<double>(rgbU8[i * 3U + 1U]);
		sumB += static_cast<double>(rgbU8[i * 3U + 2U]);
	}
	const float invCount = 1.0f / static_cast<float>(std::max<std::size_t>(1U, pxCount));
	const std::array<float, 3> meanRgb = {static_cast<float>(sumR) * invCount, static_cast<float>(sumG) * invCount, static_cast<float>(sumB) * invCount};
	const float meanLuma = 0.2126f * meanRgb[0] + 0.7152f * meanRgb[1] + 0.0722f * meanRgb[2];
	const float seamDiff = computeSeamDiff(rgbU8, width, height);
	const auto heroD = noise::normalizeVec(preset.amberDir);
	const auto grid = buildSmallAuditGrid(rgbU8, width, height, heroD);
	const float blackspotPct = computeBlackspotPct(grid, heroD, preset);
	const float minTurn = preset.blackHole.has_value() ? 2.0f : 3.0f;
	const bool passed = seamDiff < 2.8f && meanLuma >= 0.4f && meanLuma <= 30.0f && grid.turnDelta >= minTurn && blackspotPct < 0.25f;
	return {meanRgb, meanLuma, seamDiff, grid.turnDelta, blackspotPct, passed};
}

gen_model::skybox::GeneratedSkybox gen_model::skybox::generateSkyboxData(const Preset& preset, const Settings& settings) {
	if (settings.width <= 0 || settings.height <= 0) {
		throw std::invalid_argument("Skybox width and height must be positive");
	}
	const PrecomputedPreset ctx = preparePreset(preset);
	std::vector<noise::Color3> canvas(static_cast<std::size_t>(settings.width) * static_cast<std::size_t>(settings.height));
	const int threadCount = workerThreadCount(settings.height);
	std::vector<std::thread> workers;
	workers.reserve(static_cast<std::size_t>(threadCount));
	const int rowsPer = (settings.height + threadCount - 1) / threadCount;
	for (int t = 0; t < threadCount; ++t) {
		const int y0 = t * rowsPer;
		const int y1 = std::min(settings.height, y0 + rowsPer);
		if (y0 >= y1) continue;
		workers.emplace_back(renderNebulaRows, std::ref(canvas), settings.width, settings.height, y0, y1, std::cref(ctx));
	}
	for (auto& worker : workers) {
		worker.join();
	}
	splatStars(canvas, settings.width, settings.height, ctx);
	if (preset.blackHole.has_value()) {
		applyGravitationalLens(canvas, settings.width, settings.height, *preset.blackHole);
	}
	std::vector<std::uint8_t> rgbU8 = linearToSrgbU8(
		canvas, settings.width, settings.height, preset.exposure * settings.exposureScale, preset.contrast, settings.saturation
	);
	const AuditResult audit = auditSkybox(rgbU8, settings.width, settings.height, preset);
	gen_types::AssetData asset;
	asset.mesh = buildUnitSphereMesh(settings.sphereRings, settings.sphereSectors);
	asset.texture.width = settings.width;
	asset.texture.height = settings.height;
	asset.texture.channels = 3;
	asset.texture.rgba = std::move(rgbU8);
	return {std::move(asset), preset, audit};
}
