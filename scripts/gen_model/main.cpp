#include "asset_writer.hpp"
#include "asteroid_generator.hpp"
#include "asteroid_big.hpp"
#include "asteroid_small.hpp"
#include "asteroid_faceted.hpp"
#include "asteroid_ring.hpp"
#include "asteroid_trench.hpp"
#include "asteroid_station.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
	enum class Profile {
		Small,
		Big,
		Faceted,
		Ring,
		Trench,
		Station
	};

	struct Options {
		std::filesystem::path outputDirectory = "assets/Models/asteroid";
		Profile profile = Profile::Small;
		bool singleProfile = false;
		std::string basename;
		int latitudeSegments = 0;
		int longitudeSegments = 0;
		int textureWidth = 0;
		int textureHeight = 0;
	};

	int parseInteger(const char* option, const char* value) {
		try {
			return std::stoi(value);
		} catch (const std::exception&) {
			throw std::invalid_argument(std::string("Invalid value for ") + option);
		}
	}

	Options parseOptions(int argc, char** argv) {
		Options options;
		if (argc == 1) {
			return options;
		}
		if (argc == 2 && argv[1][0] != '-') {
			options.outputDirectory = argv[1];
			return options;
		}
		for (int index = 1; index < argc; ++index) {
			const std::string_view argument = argv[index];
			if (argument == "--output-dir" || argument == "--basename" || argument == "--profile" || argument == "--latitude" || argument == "--longitude" || argument == "--texture-width" || argument == "--texture-height") {
				if (index + 1 >= argc) {
					throw std::invalid_argument("Missing value for " + std::string(argument));
				}
				const char* value = argv[++index];
				if (argument == "--output-dir") {
					options.outputDirectory = value;
					continue;
				}
				if (argument == "--basename") {
					options.basename = value;
					continue;
				}
				if (argument == "--profile") {
					if (std::string_view(value) == "small") {
						options.profile = Profile::Small;
					} else if (std::string_view(value) == "big") {
						options.profile = Profile::Big;
					} else if (std::string_view(value) == "faceted") {
						options.profile = Profile::Faceted;
					} else if (std::string_view(value) == "ring" || std::string_view(value) == "cavern") {
						options.profile = Profile::Ring;
					} else if (std::string_view(value) == "trench" || std::string_view(value) == "claw") {
						options.profile = Profile::Trench;
					} else if (std::string_view(value) == "station") {
						options.profile = Profile::Station;
					} else {
						throw std::invalid_argument("Profile must be small, big, faceted, ring, cavern, trench, claw, or station");
					}
					options.singleProfile = true;
					continue;
				}
				int& target = argument == "--latitude" ? options.latitudeSegments
					: argument == "--longitude" ? options.longitudeSegments
					: argument == "--texture-width" ? options.textureWidth
					: options.textureHeight;
				target = parseInteger(argv[index - 1], value);
				continue;
			}
			throw std::invalid_argument("Unknown option: " + std::string(argument));
		}
		if (!options.singleProfile) {
			throw std::invalid_argument("--profile is required with generator options");
		}
		return options;
	}

	gen_model::asteroid::Settings applyOverrides(Options options) {
		gen_model::asteroid::Settings settings;
		if (options.profile == Profile::Big) {
			settings = gen_model::asteroid::big::settings();
		} else if (options.profile == Profile::Faceted) {
			settings = gen_model::asteroid::faceted::settings();
		} else if (options.profile == Profile::Ring) {
			settings = gen_model::asteroid::ring::settings();
		} else if (options.profile == Profile::Trench) {
			settings = gen_model::asteroid::trench::settings();
		} else {
			settings = gen_model::asteroid::small::settings();
		}
		if (options.latitudeSegments > 0) settings.latitudeSegments = options.latitudeSegments;
		if (options.longitudeSegments > 0) settings.longitudeSegments = options.longitudeSegments;
		if (options.textureWidth > 0) settings.textureWidth = options.textureWidth;
		if (options.textureHeight > 0) settings.textureHeight = options.textureHeight;
		return settings;
	}
}

static int generateStationProfile(const Options& options) {
	if (options.latitudeSegments != 0 || options.longitudeSegments != 0)
		throw std::invalid_argument("Station topology is authored; latitude and longitude overrides do not apply");
	auto settings = gen_model::asteroid::station::settings();
	if (options.textureWidth != 0)
		settings.textureWidth = options.textureWidth;
	if (options.textureHeight != 0)
		settings.textureHeight = options.textureHeight;
	const std::string basename = options.basename.empty() ? "asteroid_station" : options.basename;
	const auto station = gen_model::asteroid::station::generate(settings);
	gen_model::writeAsteroidAssets(station.asset, options.outputDirectory, basename);
	std::cout << "Generated " << basename << " in " << options.outputDirectory.string() << '\n';
	return 0;
}

int main(int argc, char** argv) {
	try {
		const Options options = parseOptions(argc, argv);
		const std::filesystem::path outputDirectory = options.outputDirectory;
		if (options.singleProfile) {
			if (options.profile == Profile::Station)
				return generateStationProfile(options);
			const auto settings = applyOverrides(options);
			const std::string defaultBasename =
				options.profile == Profile::Big ? "asteroid_big"
				: options.profile == Profile::Faceted ? "asteroid_faceted"
				: options.profile == Profile::Ring ? "asteroid_cavern"
				: options.profile == Profile::Trench ? "asteroid_claw"
				: "asteroid_small";
			const std::string basename = options.basename.empty() ? defaultBasename : options.basename;
			gen_model::writeAsteroidAssets(gen_model::asteroid::generate(settings), outputDirectory, basename);
			std::cout << "Generated " << basename << " in " << outputDirectory.string() << '\n';
			return 0;
		}
		const auto smallAsset = gen_model::asteroid::small::generate();
		gen_model::writeAsteroidAssets(smallAsset, outputDirectory, "generated_asteroid");
		gen_model::writeAsteroidAssets(smallAsset, outputDirectory, "asteroid_small");
		gen_model::writeAsteroidAssets(gen_model::asteroid::big::generate(), outputDirectory, "asteroid_big");
		gen_model::writeAsteroidAssets(gen_model::asteroid::faceted::generate(), outputDirectory, "asteroid_faceted");
		const auto cavernAsset = gen_model::asteroid::ring::generate();
		gen_model::writeAsteroidAssets(cavernAsset, outputDirectory, "asteroid_ring");
		gen_model::writeAsteroidAssets(cavernAsset, outputDirectory, "asteroid_cavern");
		const auto clawAsset = gen_model::asteroid::trench::generate();
		gen_model::writeAsteroidAssets(clawAsset, outputDirectory, "asteroid_trench");
		gen_model::writeAsteroidAssets(clawAsset, outputDirectory, "asteroid_claw");
		gen_model::writeAsteroidAssets(gen_model::asteroid::station::generate().asset, outputDirectory, "asteroid_station");
		std::cout << "Generated small, big, faceted, ring/cavern, trench/claw, and station asteroid assets in " << outputDirectory.string() << '\n';
		return 0;
	} catch (const std::exception& error) {
		std::cerr << "gen_model: " << error.what() << '\n';
		return 1;
	}
}
