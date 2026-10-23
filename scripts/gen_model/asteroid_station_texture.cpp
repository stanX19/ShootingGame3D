#include "asteroid_station_texture.hpp"

#include <algorithm>
#include <array>
#include <cmath>

static gen_model::gen_types::TextureData blankTexture(const int width, const int height) {
	return {width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width) * height * 4, 0)};
}

static float metalRelief(const float u, const float v) {
	const bool edge = u < 0.08f || u > 0.92f || v < 0.06f || v > 0.94f;
	const float rib = std::abs(std::sin(v * 25.132741f)) > 0.985f ? 0.02f : 0.0f;
	return edge ? -0.06f : rib;
}

static std::array<std::uint8_t, 4> industrialColor(const int band, const float u, const float v) {
	const std::array<std::array<int, 3>, 5> colors{{
		{112, 124, 135}, {39, 47, 58}, {245, 137, 36}, {61, 172, 239}, {220, 126, 34}
	}};
	float shade = 1.0f + metalRelief(u, v) * 4.0f;
	shade += std::sin(u * 311.0f + v * 97.0f) * 0.025f;
	if ((band == 2 || band == 3) && (u < 0.22f || u > 0.78f))
		shade *= 0.22f;
	if (band == 4 && std::fmod(u * 6.0f + v * 3.0f, 1.0f) < 0.48f)
		shade *= 0.17f;
	std::array<std::uint8_t, 4> result{0, 0, 0, 255};
	for (int channel = 0; channel < 3; ++channel)
		result[channel] = static_cast<std::uint8_t>(std::clamp(colors[band][channel] * shade, 0.0f, 255.0f));
	return result;
}

static void paintIndustrialTexel(gen_model::gen_types::AssetData& asset, const int x, const int y) {
	const int width = asset.texture.width;
	const int halfHeight = asset.texture.height / 2;
	const float atlasU = (static_cast<float>(x) + 0.5f) / width;
	const int band = std::min(4, static_cast<int>(atlasU * 5.0f));
	const float u = atlasU * 5.0f - band;
	const float v = (static_cast<float>(y - halfHeight) + 0.5f) / halfHeight;
	const auto color = industrialColor(band, u, v);
	const std::size_t offset = (static_cast<std::size_t>(y) * width + x) * 4;
	const bool lightCore = (band == 2 || band == 3) && u > 0.24f && u < 0.76f && v > 0.07f && v < 0.93f;
	const float slopeU = metalRelief(u + 5.0f / width, v) - metalRelief(u - 5.0f / width, v);
	const float slopeV = metalRelief(u, v + 1.0f / halfHeight) - metalRelief(u, v - 1.0f / halfHeight);
	const gen_model::gen_types::Point3 normal = gen_model::gen_types::normalize({-slopeU * 3.0f, -slopeV * 3.0f, 1.0f});
	const std::array<float, 3> components{normal.x, normal.y, normal.z};
	for (int channel = 0; channel < 3; ++channel) {
		asset.texture.rgba[offset + channel] = color[channel];
		asset.normalMap.rgba[offset + channel] = static_cast<std::uint8_t>((components[channel] * 0.5f + 0.5f) * 255.0f);
		asset.emissionMap.rgba[offset + channel] = lightCore ? 240 : 0;
	}
	asset.texture.rgba[offset + 3] = 255;
	asset.normalMap.rgba[offset + 3] = 255;
	asset.emissionMap.rgba[offset + 3] = 255;
}

void gen_model::asteroid::station::detail::generateTextures(
	gen_types::AssetData& station, const gen_types::AssetData& rock
) {
	const int width = rock.texture.width;
	const int height = rock.texture.height * 2;
	station.texture = blankTexture(width, height);
	station.normalMap = blankTexture(width, height);
	station.emissionMap = blankTexture(width, height);
	std::copy(rock.texture.rgba.begin(), rock.texture.rgba.end(), station.texture.rgba.begin());
	std::copy(rock.normalMap.rgba.begin(), rock.normalMap.rgba.end(), station.normalMap.rgba.begin());
	for (std::size_t offset = 3; offset < station.emissionMap.rgba.size(); offset += 4)
		station.emissionMap.rgba[offset] = 255;
	for (int y = height / 2; y < height; ++y) {
		for (int x = 0; x < width; ++x)
			paintIndustrialTexel(station, x, y);
	}
}
