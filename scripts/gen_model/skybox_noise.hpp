#pragma once

#include "gen_types.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace gen_model::skybox::noise {

	struct Color3 {
		float r = 0.0f;
		float g = 0.0f;
		float b = 0.0f;
	};

	struct Basis {
		gen_types::Point3 u{1.0f, 0.0f, 0.0f};
		gen_types::Point3 v{0.0f, 1.0f, 0.0f};
		gen_types::Point3 n{0.0f, 0.0f, 1.0f};
	};

	class SeedRng {
	public:
		explicit SeedRng(std::uint64_t seed);

		std::uint64_t nextU64();
		double uniform01();
		float uniformFloat(float low, float high);
		double uniformDouble(double low, double high);
		int uniformInt(int low, int highExclusive);
		float normalFloat(float mean, float stddev);
		std::vector<int> choiceWithoutReplacement(int upperExclusive, int count);

	private:
		std::uint64_t m_state = 0;
		bool m_hasSpare = false;
		double m_spare = 0.0;
	};

	float length(gen_types::Point3 point);
	gen_types::Point3 normalizeVec(gen_types::Point3 point);
	Color3 addColor(Color3 left, Color3 right);
	Color3 mulColor(Color3 color, float scalar);
	Color3 mixColor(Color3 left, Color3 right, float t);
	float lumaColor(Color3 color);

	float hash3(int ix, int iy, int iz, std::uint32_t seed);
	float valueNoise3(float x, float y, float z, std::uint32_t seed);
	float fbm3(float x, float y, float z, std::uint32_t seed, int octaves = 5, float lacunarity = 2.07f, float gain = 0.5f);
	float ridgedFbm3(float x, float y, float z, std::uint32_t seed, int octaves = 5, float lacunarity = 2.13f, float gain = 0.52f);
	float billowFbm3(float x, float y, float z, std::uint32_t seed, int octaves = 5, float lacunarity = 2.09f, float gain = 0.52f);

	float clamp01(float value);
	float smoothstep(float edge0, float edge1, float value);
	Basis makeBasis(gen_types::Point3 normal, gen_types::Point3 hint = {1.0f, 0.0f, 0.0f});
	Color3 rotateHueRgb(Color3 rgb, float angleRad);
	gen_types::Point3 randomUnitVec(SeedRng& rng);
	void buildDirGridRow(int width, int height, int y, std::vector<gen_types::Point3>& outDirs);

} // namespace gen_model::skybox::noise
