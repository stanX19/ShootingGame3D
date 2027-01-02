#include "skybox_features.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace {
	double integrateOrbit(double uMax, double invB2, double tUpper) {
		constexpr int QUADRATURE_STEPS = 128;
		double sum = 0.0;
		for (int k = 0; k < QUADRATURE_STEPS; ++k) {
			const double tMid = (static_cast<double>(k) + 0.5) / static_cast<double>(QUADRATURE_STEPS);
			const double t = tUpper * tMid;
			const double u = uMax * (1.0 - t * t);
			const double radicand = std::max(invB2 - u * u * (1.0 - u), 1e-18);
			sum += (2.0 * uMax * t) / std::sqrt(radicand);
		}
		return (sum / static_cast<double>(QUADRATURE_STEPS)) * tUpper;
	}

	float interpLut(float x, const gen_model::skybox::SchwarzschildLut& lut) {
		if (lut.xGrid.empty()) {
			return 0.0f;
		}
		if (x <= lut.xGrid.front()) {
			return lut.deltaGrid.front();
		}
		if (x >= lut.xGrid.back()) {
			return 0.0f;
		}
		const auto it = std::upper_bound(lut.xGrid.begin(), lut.xGrid.end(), x);
		const std::size_t idx = static_cast<std::size_t>(std::distance(lut.xGrid.begin(), it));
		const float x0 = lut.xGrid[idx - 1];
		const float x1 = lut.xGrid[idx];
		const float t = (x - x0) / std::max(x1 - x0, 1e-6f);
		return lut.deltaGrid[idx - 1] + (lut.deltaGrid[idx] - lut.deltaGrid[idx - 1]) * t;
	}

	int wrapIndex(int index, int width) {
		const int mod = index % width;
		return (mod < 0) ? (mod + width) : mod;
	}

	gen_model::skybox::noise::Color3 sampleCanvasBilinear(
		const std::vector<gen_model::skybox::noise::Color3>& canvas,
		int width,
		int height,
		gen_model::gen_types::Point3 dir
	) {
		const float twoPi = 2.0f * std::numbers::pi_v<float>;
		const float pi = std::numbers::pi_v<float>;
		const float u = 0.5f - std::atan2(dir.z, dir.x) / twoPi;
		const float v = 0.5f - std::asin(std::clamp(dir.y, -1.0f, 1.0f)) / pi;
		const float px = u * static_cast<float>(width) - 0.5f;
		const float py = std::clamp(v * static_cast<float>(height) - 0.5f, 0.0f, static_cast<float>(height - 1));
		const int x0 = static_cast<int>(std::floor(px));
		const int y0 = static_cast<int>(std::floor(py));
		const float fx = px - static_cast<float>(x0);
		const float fy = py - static_cast<float>(y0);
		const int x0w = wrapIndex(x0, width);
		const int x1w = wrapIndex(x0 + 1, width);
		const int y1 = std::min(y0 + 1, height - 1);
		const std::size_t row0 = static_cast<std::size_t>(y0) * static_cast<std::size_t>(width);
		const std::size_t row1 = static_cast<std::size_t>(y1) * static_cast<std::size_t>(width);

		const auto top = gen_model::skybox::noise::mixColor(
			canvas[row0 + static_cast<std::size_t>(x0w)],
			canvas[row0 + static_cast<std::size_t>(x1w)],
			fx
		);
		const auto bot = gen_model::skybox::noise::mixColor(
			canvas[row1 + static_cast<std::size_t>(x0w)],
			canvas[row1 + static_cast<std::size_t>(x1w)],
			fx
		);
		return gen_model::skybox::noise::mixColor(top, bot, fy);
	}

	gen_model::gen_types::Point3 dirFromPixel(float px, float py, int width, int height) {
		const float u = (px + 0.5f) / static_cast<float>(width);
		const float v = (py + 0.5f) / static_cast<float>(height);
		const float lon = (0.5f - u) * 2.0f * std::numbers::pi_v<float>;
		const float lat = (0.5f - v) * std::numbers::pi_v<float>;
		const float cosLat = std::cos(lat);
		return {cosLat * std::cos(lon), std::sin(lat), cosLat * std::sin(lon)};
	}

	struct LensSampleResult {
		gen_model::skybox::noise::Color3 accum{};
		gen_model::skybox::noise::Color3 ringSum{};
		int ringCount = 0;
	};

	LensSampleResult evaluateLensPixel(
		int xRaw,
		int y,
		int width,
		int height,
		const std::vector<gen_model::skybox::noise::Color3>& srcCanvas,
		const gen_model::skybox::BlackHoleSpec& bh,
		const gen_model::gen_types::Point3& centerDir,
		const gen_model::skybox::SchwarzschildLut& lut,
		float scaleAng
	) {
		constexpr std::array<float, 3> OFFSETS = {-1.0f / 3.0f, 0.0f, 1.0f / 3.0f};
		LensSampleResult out;
		for (const float oy : OFFSETS) {
			for (const float ox : OFFSETS) {
				const auto dSub = dirFromPixel(static_cast<float>(xRaw) + ox, static_cast<float>(y) + oy, width, height);
				const float dotC = std::clamp(gen_model::gen_types::dot(dSub, centerDir), -1.0f, 1.0f);
				const float alpha = std::acos(dotC);
				const float xVal = alpha / bh.shadowRadius;
				const auto radRaw = dSub - centerDir * dotC;
				const float radLen = std::max(gen_model::skybox::noise::length(radRaw), 1e-6f);
				const auto radDir = radRaw * (1.0f / radLen);
				const float deltaPhys = interpLut(xVal, lut);
				const float taper = 1.0f - gen_model::skybox::noise::smoothstep(bh.lensFadeIn, bh.lensFadeOut, xVal);
				const float thetaSrc = alpha - deltaPhys * scaleAng * taper;
				const auto dBent = centerDir * std::cos(thetaSrc) + radDir * std::sin(thetaSrc);
				const auto col = sampleCanvasBilinear(srcCanvas, width, height, dBent);
				const float edgeKeep = gen_model::skybox::noise::smoothstep(1.00f, 1.045f, xVal);
				out.accum = gen_model::skybox::noise::addColor(out.accum, gen_model::skybox::noise::mulColor(col, edgeKeep));
				if (oy == 0.0f && ox == 0.0f && xVal >= 1.15f && xVal <= 2.35f) {
					out.ringSum = gen_model::skybox::noise::addColor(out.ringSum, col);
					++out.ringCount;
				}
			}
		}
		return out;
	}
	double solvePeriapsis(double invB2, double u0) {
		double lo = u0;
		double hi = 2.0 / 3.0;
		for (int iter = 0; iter < 36; ++iter) {
			const double mid = 0.5 * (lo + hi);
			if (invB2 - mid * mid * (1.0 - mid) > 0.0) {
				lo = mid;
			} else {
				hi = mid;
			}
		}
		return 0.5 * (lo + hi);
	}

	struct LensPixelUpdate {
		std::size_t idx = 0;
		float x0 = 0.0f;
		gen_model::skybox::noise::Color3 warped{};
	};

	struct LensRoiBounds {
		int yStart = 0;
		int yEnd = 0;
		int cx = 0;
		int halfX = 0;
		float alphaMax = 0.0f;
		float scaleAng = 0.0f;
	};

	LensRoiBounds computeLensRoi(
		gen_model::gen_types::Point3 centerDir,
		int width,
		int height,
		const gen_model::skybox::BlackHoleSpec& blackHole,
		float alphaCrit
	) {
		const float alphaMax = blackHole.shadowRadius * blackHole.lensFadeOut;
		const float scaleAng = blackHole.shadowRadius / std::max(alphaCrit, 1e-6f);
		const float latC = std::asin(std::clamp(centerDir.y, -1.0f, 1.0f));
		const float lonC = std::atan2(centerDir.z, centerDir.x);
		const float uC = 0.5f - lonC / (2.0f * std::numbers::pi_v<float>);
		const float vC = 0.5f - latC / std::numbers::pi_v<float>;
		const float cosLatMin = std::max(std::cos(std::min(std::abs(latC) + alphaMax, std::numbers::pi_v<float> * 0.49f)), 0.08f);
		const int halfY = static_cast<int>(std::ceil((alphaMax / std::numbers::pi_v<float>) * static_cast<float>(height))) + 2;
		const int halfX = std::min(width / 2, static_cast<int>(std::ceil((alphaMax / (2.0f * std::numbers::pi_v<float> * cosLatMin)) * static_cast<float>(width))) + 2);
		const int cy = static_cast<int>(std::llround(vC * static_cast<float>(height) - 0.5f));
		const int cx = static_cast<int>(std::llround(uC * static_cast<float>(width) - 0.5f));
		return {std::max(0, cy - halfY), std::min(height, cy + halfY + 1), cx, halfX, alphaMax, scaleAng};
	}

	void collectLensRowUpdates(
		int y,
		int width,
		int height,
		const std::vector<gen_model::skybox::noise::Color3>& srcCanvas,
		const gen_model::skybox::BlackHoleSpec& blackHole,
		gen_model::gen_types::Point3 centerDir,
		const gen_model::skybox::SchwarzschildLut& lut,
		const LensRoiBounds& roi,
		std::vector<LensPixelUpdate>& updates,
		gen_model::skybox::noise::Color3& ringSum,
		int& ringCount
	) {
		for (int xRaw = roi.cx - roi.halfX; xRaw <= roi.cx + roi.halfX; ++xRaw) {
			const auto d0 = dirFromPixel(static_cast<float>(xRaw), static_cast<float>(y), width, height);
			const float alpha0 = std::acos(std::clamp(gen_model::gen_types::dot(d0, centerDir), -1.0f, 1.0f));
			if (alpha0 >= roi.alphaMax) {
				continue;
			}
			const auto res = evaluateLensPixel(xRaw, y, width, height, srcCanvas, blackHole, centerDir, lut, roi.scaleAng);
			ringSum = gen_model::skybox::noise::addColor(ringSum, res.ringSum);
			ringCount += res.ringCount;
			const int xw = wrapIndex(xRaw, width);
			updates.push_back({
				static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(xw),
				alpha0 / blackHole.shadowRadius,
				gen_model::skybox::noise::mulColor(res.accum, 1.0f / 9.0f)
			});
		}
	}

	gen_model::skybox::noise::Color3 resolvePhotonRingColor(gen_model::skybox::noise::Color3 ringSum, int ringCount) {
		gen_model::skybox::noise::Color3 ringCol{0.04f, 0.04f, 0.06f};
		if (ringCount > 0) {
			const float invCount = 1.0f / static_cast<float>(ringCount);
			ringCol = {
				std::max(ringSum.r * invCount, 0.04f),
				std::max(ringSum.g * invCount, 0.04f),
				std::max(ringSum.b * invCount, 0.06f)
			};
		}
		const float ringMax = std::max({ringCol.r, ringCol.g, ringCol.b, 1e-4f});
		return gen_model::skybox::noise::mulColor(ringCol, 1.0f / ringMax);
	}
}

gen_model::skybox::noise::Color3 gen_model::skybox::evalSpiralGalaxyPixel(
	gen_types::Point3 dir,
	const GalaxySpec& galaxy,
	const noise::Basis& basis,
	float wisps,
	float fine,
	float micro
) {
	const float facing = gen_types::dot(dir, basis.n);
	if (facing <= 0.65f) {
		return {};
	}
	const float lx = gen_types::dot(dir, basis.u) / galaxy.radius;
	const float ly = gen_types::dot(dir, basis.v) / (galaxy.radius * galaxy.ellipticity);
	const float r = std::sqrt(lx * lx + ly * ly);
	const float ang = std::atan2(ly, lx);
	const float phaseWarp = (wisps - 0.5f) * 1.15f + (fine - 0.5f) * 0.45f;
	const float armBlend = noise::smoothstep(0.06f, 0.28f, r);
	const float rawWave = 0.5f + 0.5f * std::cos(galaxy.armCount * ang + r * galaxy.twist + phaseWarp);
	const float spiralWave = 0.5f + (rawWave - 0.5f) * armBlend;
	const float arms = std::pow(spiralWave, 2.8f);
	const float dustLanes = std::exp(-std::pow(noise::clamp01(1.0f - spiralWave) * fine, 1.25f) * 3.8f);
	const float radialEnv = std::exp(-r * r * galaxy.falloff);
	const float knots = std::pow(noise::clamp01(fine * 0.45f + micro * 0.55f), 5.2f) * (0.25f + 0.75f * arms) * radialEnv;
	const float granularity = 0.45f + 1.05f * micro;
	const float disk = radialEnv * (0.14f + 1.15f * arms) * (0.35f + 0.80f * wisps) * dustLanes * granularity;
	const float core = std::exp(-r * r * galaxy.bulgeWeight) * (1.65f + 0.45f * wisps);
	const float halo = std::exp(-r * r * std::max(galaxy.falloff * 0.42f, 0.70f)) * 0.14f * (0.65f + 0.50f * micro);
	const float facingFade = noise::smoothstep(0.65f, 0.78f, facing);
	const auto haloCol = noise::addColor(noise::mulColor(galaxy.armCol, 0.55f), noise::mulColor(galaxy.coreCol, 0.45f));
	const auto total = noise::addColor(
		noise::addColor(noise::mulColor(galaxy.armCol, disk + knots * 3.6f), noise::mulColor(galaxy.coreCol, core)),
		noise::mulColor(haloCol, halo)
	);
	return noise::mulColor(total, facingFade);
}

gen_model::skybox::noise::Color3 gen_model::skybox::evalSupernovaRemnantPixel(
	gen_types::Point3 dir,
	const SupernovaSpec& supernova,
	float broad,
	float wisps,
	float laceInput
) {
	const float dotC = std::clamp(gen_types::dot(dir, supernova.dir), -1.0f, 1.0f);
	const float ang = std::acos(dotC);
	const float radius = supernova.radius;
	if (ang >= radius * 1.95f) {
		return {};
	}
	const float angW = ang + (broad - 0.5f) * 0.24f + (wisps - 0.5f) * 0.09f;
	const float dotB = gen_types::dot(dir, supernova.biasDir);
	const float asym = 0.42f + 0.85f * noise::smoothstep(-0.4f, 0.65f, dotB);
	const float lace = std::pow(noise::clamp01(laceInput * 0.62f + wisps * 0.38f), 1.9f);
	const float outerTerm = (angW - radius) / supernova.shellWidth;
	const float innerTerm = (angW - radius * 0.66f) / (supernova.shellWidth * 1.45f);
	const float veilTerm = angW / (radius * 1.45f);
	const float outerShell = std::exp(-outerTerm * outerTerm) * (0.30f + 1.65f * lace) * asym;
	const float innerShock = std::exp(-innerTerm * innerTerm) * (0.24f + 1.15f * wisps) * asym;
	const float ejectaVeil = std::exp(-veilTerm * veilTerm) * (0.14f + 0.45f * broad) * asym * 0.42f;
	const float interior = noise::smoothstep(radius * 1.06f, 0.0f, angW) * (0.20f + 0.58f * wisps) * 0.44f;
	const float c0 = ang / 0.018f;
	const float c1 = ang / 0.055f;
	const float core = std::exp(-c0 * c0) * 1.65f + std::exp(-c1 * c1) * 0.28f;
	const auto coreTint = noise::addColor(noise::mulColor(supernova.colCore, 0.65f), {0.35f, 0.336f, 0.322f});
	return noise::addColor(
		noise::addColor(
			noise::mulColor(supernova.colOuter, outerShell + ejectaVeil * 0.45f),
			noise::mulColor(supernova.colInner, innerShock + interior + ejectaVeil * 0.35f)
		),
		noise::mulColor(coreTint, core)
	);
}

gen_model::skybox::SchwarzschildLut gen_model::skybox::buildSchwarzschildLut(float camDistance, float xMax, int sampleCount) {
	const double dCam = static_cast<double>(camDistance);
	const double bCrit = 1.5 * std::sqrt(3.0);
	const double alphaCrit = std::asin(std::min(bCrit / dCam, 0.999));
	const double u0 = 1.0 / dCam;
	const double capDelta = std::numbers::pi + 0.5;

	SchwarzschildLut lut;
	lut.alphaCrit = static_cast<float>(alphaCrit);
	lut.xGrid.resize(static_cast<std::size_t>(sampleCount));
	lut.deltaGrid.resize(static_cast<std::size_t>(sampleCount));
	for (int i = 0; i < sampleCount; ++i) {
		const double frac = (sampleCount > 1) ? static_cast<double>(i) / static_cast<double>(sampleCount - 1) : 0.0;
		const double x = 1.0005 + frac * (static_cast<double>(xMax) - 1.0005);
		const double aPhys = std::min(x * alphaCrit, 0.98 * std::numbers::pi * 0.5);
		const double b = std::max(dCam * std::sin(aPhys), bCrit * 1.0002);
		const double invB2 = 1.0 / (b * b);
		const double uMax = solvePeriapsis(invB2, u0);
		const double phiOut = integrateOrbit(uMax, invB2, 1.0);
		const double tCam = std::sqrt(std::clamp(1.0 - u0 / std::max(uMax, u0 * 1.0001), 0.0, 1.0));
		const double phiIn = integrateOrbit(uMax, invB2, tCam);
		const double delta = std::clamp((phiIn + phiOut) - (std::numbers::pi - aPhys), 0.0, capDelta);
		lut.xGrid[static_cast<std::size_t>(i)] = static_cast<float>(x);
		lut.deltaGrid[static_cast<std::size_t>(i)] = static_cast<float>(delta);
	}
	return lut;
}

void gen_model::skybox::applyGravitationalLens(
	std::vector<noise::Color3>& canvas,
	int width,
	int height,
	const BlackHoleSpec& blackHole
) {
	const auto c = noise::normalizeVec(blackHole.dir);
	const auto lut = buildSchwarzschildLut(blackHole.lensDistance, blackHole.lensFadeOut + 0.2f);
	const auto roi = computeLensRoi(c, width, height, blackHole, lut.alphaCrit);
	const int xCount = roi.halfX * 2 + 1;
	const std::vector<noise::Color3> srcCanvas = canvas;

	noise::Color3 ringSum{};
	int ringCount = 0;
	std::vector<LensPixelUpdate> updates;
	updates.reserve(static_cast<std::size_t>(std::max(0, roi.yEnd - roi.yStart)) * static_cast<std::size_t>(std::max(0, xCount)) / 2);
	for (int y = roi.yStart; y < roi.yEnd; ++y) {
		collectLensRowUpdates(y, width, height, srcCanvas, blackHole, c, lut, roi, updates, ringSum, ringCount);
	}

	const auto ringCol = resolvePhotonRingColor(ringSum, ringCount);
	const bool addGlint = blackHole.photonGlint > 0.0f && ringCount > 0;
	for (const auto& upd : updates) {
		noise::Color3 finalCol = upd.warped;
		if (addGlint) {
			const float d = (upd.x0 - 1.06f) / 0.065f;
			const float glint = std::exp(-d * d) * noise::smoothstep(0.99f, 1.03f, upd.x0) * blackHole.photonGlint;
			finalCol = noise::addColor(finalCol, noise::mulColor(ringCol, glint));
		}
		canvas[upd.idx] = finalCol;
	}
}
