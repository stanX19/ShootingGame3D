#include "skybox_noise.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
	constexpr float INV_UINT32_MAX = 1.0f / 4294967295.0f;
	constexpr float INV_SQRT3 = 0.5773502691896258f;
	constexpr double INV_U53 = 1.0 / 9007199254740992.0;

	std::uint64_t splitMix64(std::uint64_t value) {
		value += 0x9e3779b97f4a7c15ULL;
		value = (value ^ (value >> 30U)) * 0xbf58476d1ce4e5b9ULL;
		value = (value ^ (value >> 27U)) * 0x94d049bb133111ebULL;
		return value ^ (value >> 31U);
	}

	float wrapOffset(int index, float step) {
		const float wrapped = std::fmod(static_cast<float>(index) * step, 7.0f);
		return wrapped - 3.5f;
	}
}

gen_model::skybox::noise::SeedRng::SeedRng(std::uint64_t seed)
	: m_state(splitMix64(seed)) {
}

std::uint64_t gen_model::skybox::noise::SeedRng::nextU64() {
	m_state = splitMix64(m_state);
	return m_state;
}

double gen_model::skybox::noise::SeedRng::uniform01() {
	return static_cast<double>(nextU64() >> 11U) * INV_U53;
}

float gen_model::skybox::noise::SeedRng::uniformFloat(float low, float high) {
	return low + static_cast<float>(uniform01()) * (high - low);
}

double gen_model::skybox::noise::SeedRng::uniformDouble(double low, double high) {
	return low + uniform01() * (high - low);
}

int gen_model::skybox::noise::SeedRng::uniformInt(int low, int highExclusive) {
	if (highExclusive <= low) {
		return low;
	}
	const std::uint64_t span = static_cast<std::uint64_t>(highExclusive - low);
	return low + static_cast<int>(nextU64() % span);
}

float gen_model::skybox::noise::SeedRng::normalFloat(float mean, float stddev) {
	if (m_hasSpare) {
		m_hasSpare = false;
		return mean + static_cast<float>(m_spare) * stddev;
	}
	const double u1 = std::max(uniform01(), 1e-12);
	const double u2 = uniform01();
	const double mag = std::sqrt(-2.0 * std::log(u1));
	const double angle = 2.0 * std::numbers::pi * u2;
	m_spare = mag * std::sin(angle);
	m_hasSpare = true;
	return mean + static_cast<float>(mag * std::cos(angle)) * stddev;
}

std::vector<int> gen_model::skybox::noise::SeedRng::choiceWithoutReplacement(int upperExclusive, int count) {
	std::vector<int> pool;
	pool.reserve(static_cast<std::size_t>(std::max(0, upperExclusive)));
	for (int i = 0; i < upperExclusive; ++i) {
		pool.push_back(i);
	}
	const int take = std::clamp(count, 0, upperExclusive);
	for (int i = 0; i < take; ++i) {
		const int swapIdx = uniformInt(i, upperExclusive);
		std::swap(pool[static_cast<std::size_t>(i)], pool[static_cast<std::size_t>(swapIdx)]);
	}
	pool.resize(static_cast<std::size_t>(take));
	return pool;
}

float gen_model::skybox::noise::length(gen_types::Point3 point) {
	return std::sqrt(point.x * point.x + point.y * point.y + point.z * point.z);
}

gen_model::gen_types::Point3 gen_model::skybox::noise::normalizeVec(gen_types::Point3 point) {
	const float denom = std::max(length(point), 1e-8f);
	return {point.x / denom, point.y / denom, point.z / denom};
}

gen_model::skybox::noise::Color3 gen_model::skybox::noise::addColor(Color3 left, Color3 right) {
	return {left.r + right.r, left.g + right.g, left.b + right.b};
}

gen_model::skybox::noise::Color3 gen_model::skybox::noise::mulColor(Color3 color, float scalar) {
	return {color.r * scalar, color.g * scalar, color.b * scalar};
}

gen_model::skybox::noise::Color3 gen_model::skybox::noise::mixColor(Color3 left, Color3 right, float t) {
	return {
		left.r + (right.r - left.r) * t,
		left.g + (right.g - left.g) * t,
		left.b + (right.b - left.b) * t
	};
}

float gen_model::skybox::noise::lumaColor(Color3 color) {
	return 0.2126f * color.r + 0.7152f * color.g + 0.0722f * color.b;
}

float gen_model::skybox::noise::hash3(int ix, int iy, int iz, std::uint32_t seed) {
	std::uint32_t h = static_cast<std::uint32_t>(ix) * 374761393U
		+ static_cast<std::uint32_t>(iy) * 668265263U
		+ static_cast<std::uint32_t>(iz) * 2147483647U
		+ seed;
	h = (h ^ (h >> 13U)) * 1274126177U;
	h = h ^ (h >> 16U);
	return static_cast<float>(h) * INV_UINT32_MAX;
}

float gen_model::skybox::noise::valueNoise3(float x, float y, float z, std::uint32_t seed) {
	const int ix = static_cast<int>(std::floor(x));
	const int iy = static_cast<int>(std::floor(y));
	const int iz = static_cast<int>(std::floor(z));
	const float fx = x - static_cast<float>(ix);
	const float fy = y - static_cast<float>(iy);
	const float fz = z - static_cast<float>(iz);
	const float ux = fx * fx * (3.0f - 2.0f * fx);
	const float uy = fy * fy * (3.0f - 2.0f * fy);
	const float uz = fz * fz * (3.0f - 2.0f * fz);

	const float c000 = hash3(ix, iy, iz, seed);
	const float c100 = hash3(ix + 1, iy, iz, seed);
	const float c010 = hash3(ix, iy + 1, iz, seed);
	const float c110 = hash3(ix + 1, iy + 1, iz, seed);
	const float c001 = hash3(ix, iy, iz + 1, seed);
	const float c101 = hash3(ix + 1, iy, iz + 1, seed);
	const float c011 = hash3(ix, iy + 1, iz + 1, seed);
	const float c111 = hash3(ix + 1, iy + 1, iz + 1, seed);

	const float x00 = c000 + (c100 - c000) * ux;
	const float x10 = c010 + (c110 - c010) * ux;
	const float x01 = c001 + (c101 - c001) * ux;
	const float x11 = c011 + (c111 - c011) * ux;
	const float y0 = x00 + (x10 - x00) * uy;
	const float y1 = x01 + (x11 - x01) * uy;
	return y0 + (y1 - y0) * uz;
}

float gen_model::skybox::noise::fbm3(
	float x,
	float y,
	float z,
	std::uint32_t seed,
	int octaves,
	float lacunarity,
	float gain
) {
	float total = 0.0f;
	float amp = 0.5f;
	float freq = 1.0f;
	float norm = 0.0f;
	for (int i = 0; i < octaves; ++i) {
		total += amp * valueNoise3(x * freq, y * freq, z * freq, seed + static_cast<std::uint32_t>(i * 97));
		norm += amp;
		freq *= lacunarity;
		amp *= gain;
	}
	return total / std::max(norm, 1e-6f);
}

float gen_model::skybox::noise::ridgedFbm3(
	float x,
	float y,
	float z,
	std::uint32_t seed,
	int octaves,
	float lacunarity,
	float gain
) {
	float total = 0.0f;
	float amp = 0.5f;
	float freq = 1.0f;
	float norm = 0.0f;
	for (int i = 0; i < octaves; ++i) {
		const float n = valueNoise3(x * freq, y * freq, z * freq, seed + static_cast<std::uint32_t>(i * 131));
		const float r = 1.0f - std::abs(n * 2.0f - 1.0f);
		total += amp * (r * r);
		norm += amp;
		freq *= lacunarity;
		amp *= gain;
	}
	return total / std::max(norm, 1e-6f);
}

float gen_model::skybox::noise::billowFbm3(
	float x,
	float y,
	float z,
	std::uint32_t seed,
	int octaves,
	float lacunarity,
	float gain
) {
	float total = 0.0f;
	float amp = 0.55f;
	float freq = 1.0f;
	float norm = 0.0f;
	for (int i = 0; i < octaves; ++i) {
		const float ox = wrapOffset(i, 1.73f);
		const float oy = wrapOffset(i, 2.41f);
		const float oz = wrapOffset(i, 3.17f);
		const float n = valueNoise3(
			x * freq + ox,
			y * freq + oy,
			z * freq + oz,
			seed + static_cast<std::uint32_t>(i * 157)
		);
		total += amp * n;
		norm += amp;
		freq *= lacunarity;
		amp *= gain;
	}
	return total / std::max(norm, 1e-6f);
}

float gen_model::skybox::noise::clamp01(float value) {
	return std::clamp(value, 0.0f, 1.0f);
}

float gen_model::skybox::noise::smoothstep(float edge0, float edge1, float value) {
	const float t = clamp01((value - edge0) / (edge1 - edge0));
	return t * t * (3.0f - 2.0f * t);
}

gen_model::skybox::noise::Basis gen_model::skybox::noise::makeBasis(gen_types::Point3 normal, gen_types::Point3 hint) {
	const gen_types::Point3 n = normalizeVec(normal);
	const gen_types::Point3 hintNorm = normalizeVec(hint);
	gen_types::Point3 h = hint;
	if (std::abs(gen_types::dot(n, hintNorm)) > 0.9f) {
		h = {0.0f, 0.0f, 1.0f};
	}
	const gen_types::Point3 u = normalizeVec(gen_types::cross(h, n));
	const gen_types::Point3 v = normalizeVec(gen_types::cross(n, u));
	return {u, v, n};
}

gen_model::skybox::noise::Color3 gen_model::skybox::noise::rotateHueRgb(Color3 rgb, float angleRad) {
	if (std::abs(angleRad) < 1e-5f) {
		return rgb;
	}
	const gen_types::Point3 k{INV_SQRT3, INV_SQRT3, INV_SQRT3};
	const gen_types::Point3 c{rgb.r, rgb.g, rgb.b};
	const float cosA = std::cos(angleRad);
	const float sinA = std::sin(angleRad);
	const gen_types::Point3 crossKc = gen_types::cross(k, c);
	const float kDotC = gen_types::dot(k, c) * (1.0f - cosA);
	return {
		std::max(0.0f, c.x * cosA + crossKc.x * sinA + k.x * kDotC),
		std::max(0.0f, c.y * cosA + crossKc.y * sinA + k.y * kDotC),
		std::max(0.0f, c.z * cosA + crossKc.z * sinA + k.z * kDotC)
	};
}

gen_model::gen_types::Point3 gen_model::skybox::noise::randomUnitVec(SeedRng& rng) {
	const float z = rng.uniformFloat(-1.0f, 1.0f);
	const float phi = rng.uniformFloat(0.0f, 2.0f * std::numbers::pi_v<float>);
	const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
	return {r * std::cos(phi), z, r * std::sin(phi)};
}

void gen_model::skybox::noise::buildDirGridRow(int width, int height, int y, std::vector<gen_types::Point3>& outDirs) {
	outDirs.resize(static_cast<std::size_t>(width));
	const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height);
	const float lat = (0.5f - v) * std::numbers::pi_v<float>;
	const float cosLat = std::cos(lat);
	const float sinLat = std::sin(lat);
	const float invW = 1.0f / static_cast<float>(width);
	const float twoPi = 2.0f * std::numbers::pi_v<float>;
	for (int x = 0; x < width; ++x) {
		const float u = (static_cast<float>(x) + 0.5f) * invW;
		const float lon = (0.5f - u) * twoPi;
		outDirs[static_cast<std::size_t>(x)] = {cosLat * std::cos(lon), sinLat, cosLat * std::sin(lon)};
	}
}
