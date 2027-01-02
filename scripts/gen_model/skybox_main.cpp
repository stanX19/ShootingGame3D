#include "asset_writer.hpp"
#include "skybox_generator.hpp"
#include "skybox_noise.hpp"
#include "skybox_palettes.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
	struct CliArgs {
		int count = 10;
		std::uint32_t seed = 1337U;
		std::string seedsCsv;
		std::string archetype;
		gen_model::skybox::Settings settings;
		std::string outDir = "../scratch/model-qc/skybox";
		bool exportObj = true;
		bool distinctPalettes = true;
	};

	struct BatchItem {
		std::uint32_t seed = 0;
		std::optional<int> paletteIndex;
		std::optional<gen_model::skybox::Archetype> archetype;
	};

	struct ManifestEntry {
		std::string id;
		std::string fileRel;
		std::string objRel;
		std::string mtlRel;
		std::uint32_t seed = 0;
		std::string palette;
		std::string archetype;
		int width = 0;
		int height = 0;
		float exposureScale = 0.0f;
		float saturation = 0.0f;
		std::string sha256;
		gen_model::gen_types::Point3 heroDir{};
		gen_model::gen_types::Point3 galNormal{};
		gen_model::skybox::AuditResult audit{};
	};

	std::uint32_t rotr(std::uint32_t value, unsigned int shift) {
		return (value >> shift) | (value << (32U - shift));
	}

	void compressSha256Block(
		std::array<std::uint32_t, 8>& h,
		const std::uint8_t* block,
		const std::array<std::uint32_t, 64>& k
	) {
		std::array<std::uint32_t, 64> w{};
		for (std::size_t i = 0; i < 16U; ++i) {
			const std::size_t b = i * 4U;
			w[i] = (static_cast<std::uint32_t>(block[b]) << 24U) | (static_cast<std::uint32_t>(block[b + 1U]) << 16U)
				| (static_cast<std::uint32_t>(block[b + 2U]) << 8U) | static_cast<std::uint32_t>(block[b + 3U]);
		}
		for (std::size_t i = 16U; i < 64U; ++i) {
			const std::uint32_t s0 = rotr(w[i - 15U], 7U) ^ rotr(w[i - 15U], 18U) ^ (w[i - 15U] >> 3U);
			const std::uint32_t s1 = rotr(w[i - 2U], 17U) ^ rotr(w[i - 2U], 19U) ^ (w[i - 2U] >> 10U);
			w[i] = w[i - 16U] + s0 + w[i - 7U] + s1;
		}
		std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
		for (std::size_t i = 0; i < 64U; ++i) {
			const std::uint32_t s1 = rotr(e, 6U) ^ rotr(e, 11U) ^ rotr(e, 25U);
			const std::uint32_t ch = (e & f) ^ ((~e) & g);
			const std::uint32_t t1 = hh + s1 + ch + k[i] + w[i];
			const std::uint32_t s0 = rotr(a, 2U) ^ rotr(a, 13U) ^ rotr(a, 22U);
			const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
			hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + s0 + maj;
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
	}

	std::string sha256FileHex(const std::filesystem::path& path) {
		static constexpr std::array<std::uint32_t, 64> K = {
			0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
			0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
			0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
			0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
			0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
			0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
			0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
			0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
		};
		std::ifstream input(path, std::ios::binary);
		std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
		const std::uint64_t bitLen = static_cast<std::uint64_t>(data.size()) * 8ULL;
		data.push_back(0x80U);
		while ((data.size() % 64U) != 56U) {
			data.push_back(0U);
		}
		for (int i = 7; i >= 0; --i) {
			data.push_back(static_cast<std::uint8_t>((bitLen >> (i * 8)) & 0xffULL));
		}
		std::array<std::uint32_t, 8> h = {
			0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
			0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U
		};
		for (std::size_t off = 0; off < data.size(); off += 64U) {
			compressSha256Block(h, data.data() + off, K);
		}
		std::ostringstream oss;
		oss << std::hex << std::setfill('0');
		for (const std::uint32_t word : h) {
			oss << std::setw(8) << word;
		}
		return oss.str();
	}

	std::string requireArgValue(int& i, int argc, char** argv, const char* flag) {
		if (i + 1 >= argc) {
			throw std::invalid_argument(std::string("Missing value for flag: ") + flag);
		}
		++i;
		return argv[i];
	}

	CliArgs parseArgs(int argc, char** argv) {
		CliArgs args;
		for (int i = 1; i < argc; ++i) {
			const std::string flag = argv[i];
			if (flag == "--count") args.count = std::stoi(requireArgValue(i, argc, argv, "--count"));
			else if (flag == "--seed") args.seed = static_cast<std::uint32_t>(std::stoul(requireArgValue(i, argc, argv, "--seed")));
			else if (flag == "--seeds") args.seedsCsv = requireArgValue(i, argc, argv, "--seeds");
			else if (flag == "--archetype") args.archetype = requireArgValue(i, argc, argv, "--archetype");
			else if (flag == "--exposure-scale") args.settings.exposureScale = std::stof(requireArgValue(i, argc, argv, "--exposure-scale"));
			else if (flag == "--saturation") args.settings.saturation = std::stof(requireArgValue(i, argc, argv, "--saturation"));
			else if (flag == "--width") args.settings.width = std::stoi(requireArgValue(i, argc, argv, "--width"));
			else if (flag == "--height") args.settings.height = std::stoi(requireArgValue(i, argc, argv, "--height"));
			else if (flag == "--out") args.outDir = requireArgValue(i, argc, argv, "--out");
			else if (flag == "--no-obj") args.exportObj = false;
			else if (flag == "--no-distinct-palettes") args.distinctPalettes = false;
			else throw std::invalid_argument("Unknown flag: " + flag);
		}
		return args;
	}

	std::vector<BatchItem> parseSeedsCsv(
		const std::string& csv,
		std::optional<gen_model::skybox::Archetype> explicitArch
	) {
		std::vector<BatchItem> items;
		std::stringstream ss(csv);
		std::string tok;
		while (std::getline(ss, tok, ',')) {
			if (!tok.empty()) {
				items.push_back({static_cast<std::uint32_t>(std::stoul(tok)), std::nullopt, explicitArch});
			}
		}
		return items;
	}

	std::vector<BatchItem> resolveSeedList(const CliArgs& args) {
		std::optional<gen_model::skybox::Archetype> explicitArch;
		if (!args.archetype.empty()) {
			explicitArch = gen_model::skybox::parseArchetype(args.archetype);
			if (!explicitArch.has_value()) {
				throw std::invalid_argument("Invalid archetype: " + args.archetype);
			}
		}
		if (!args.seedsCsv.empty()) {
			return parseSeedsCsv(args.seedsCsv, explicitArch);
		}
		static constexpr std::array<gen_model::skybox::Archetype, 10> CYCLE = {
			gen_model::skybox::Archetype::MilkyWay, gen_model::skybox::Archetype::NebulaPillars,
			gen_model::skybox::Archetype::SupernovaShell, gen_model::skybox::Archetype::BlackHole,
			gen_model::skybox::Archetype::MilkyWay, gen_model::skybox::Archetype::NebulaPillars,
			gen_model::skybox::Archetype::SupernovaShell, gen_model::skybox::Archetype::BlackHole,
			gen_model::skybox::Archetype::NebulaPillars, gen_model::skybox::Archetype::MilkyWay
		};
		std::vector<BatchItem> items;
		gen_model::skybox::noise::SeedRng rng(args.seed);
		for (int i = 0; i < args.count; ++i) {
			const auto itemSeed = static_cast<std::uint32_t>(rng.uniformInt(1000, 999999));
			const std::optional<int> palIdx = args.distinctPalettes ? std::optional<int>(i) : std::nullopt;
			const std::optional<gen_model::skybox::Archetype> arch = explicitArch.has_value()
				? explicitArch
				: (args.distinctPalettes ? std::optional<gen_model::skybox::Archetype>(CYCLE[static_cast<std::size_t>(i % 10)]) : std::nullopt);
			items.push_back({itemSeed, palIdx, arch});
		}
		return items;
	}

	void writeManifest(
		const std::filesystem::path& path,
		const CliArgs& args,
		const std::vector<ManifestEntry>& entries
	) {
		std::ofstream out(path);
		if (!out) {
			throw std::runtime_error("Unable to write manifest: " + path.string());
		}
		out << "{\n"
			<< "  \"masterSeed\": " << args.seed << ",\n"
			<< "  \"count\": " << entries.size() << ",\n"
			<< "  \"width\": " << args.settings.width << ",\n"
			<< "  \"height\": " << args.settings.height << ",\n"
			<< "  \"exposureScale\": " << args.settings.exposureScale << ",\n"
			<< "  \"saturation\": " << args.settings.saturation << ",\n"
			<< "  \"skyboxes\": [\n";
		for (std::size_t i = 0; i < entries.size(); ++i) {
			const auto& e = entries[i];
			out << "    {\n"
				<< "      \"id\": \"" << e.id << "\",\n"
				<< "      \"file\": \"" << e.fileRel << "\",\n"
				<< "      \"obj\": " << (e.objRel.empty() ? "null" : ("\"" + e.objRel + "\"")) << ",\n"
				<< "      \"mtl\": " << (e.mtlRel.empty() ? "null" : ("\"" + e.mtlRel + "\"")) << ",\n"
				<< "      \"seed\": " << e.seed << ",\n"
				<< "      \"palette\": \"" << e.palette << "\",\n"
				<< "      \"archetype\": \"" << e.archetype << "\",\n"
				<< "      \"width\": " << e.width << ",\n"
				<< "      \"height\": " << e.height << ",\n"
				<< "      \"exposureScale\": " << e.exposureScale << ",\n"
				<< "      \"saturation\": " << e.saturation << ",\n"
				<< "      \"sha256\": \"" << e.sha256 << "\",\n"
				<< "      \"heroDir\": [" << e.heroDir.x << ", " << e.heroDir.y << ", " << e.heroDir.z << "],\n"
				<< "      \"galNormal\": [" << e.galNormal.x << ", " << e.galNormal.y << ", " << e.galNormal.z << "],\n"
				<< "      \"audit\": {\n"
				<< "        \"meanRgb\": [" << e.audit.meanRgb[0] << ", " << e.audit.meanRgb[1] << ", " << e.audit.meanRgb[2] << "],\n"
				<< "        \"meanLuma\": " << e.audit.meanLuma << ",\n"
				<< "        \"seamDiff\": " << e.audit.seamDiff << ",\n"
				<< "        \"turnDeltaRgb\": " << e.audit.turnDeltaRgb << ",\n"
				<< "        \"blackspotPct\": " << e.audit.blackspotPct << ",\n"
				<< "        \"passed\": " << (e.audit.passed ? "true" : "false") << "\n"
				<< "      }\n"
				<< "    }" << ((i + 1U < entries.size()) ? "," : "") << "\n";
		}
		out << "  ]\n}\n";
	}
	ManifestEntry processSkyboxItem(
		std::size_t index,
		const BatchItem& item,
		const CliArgs& args,
		const std::filesystem::path& outDir
	) {
		const auto t0 = std::chrono::steady_clock::now();
		const auto preset = gen_model::skybox::buildPreset(item.seed, item.paletteIndex, item.archetype);
		std::ostringstream stemSs;
		stemSs << "skybox_" << std::setw(2) << std::setfill('0') << (index + 1U)
			<< "_" << gen_model::skybox::archetypeName(preset.archetype)
			<< "_" << preset.paletteName << "_" << preset.seed;
		const std::string stem = stemSs.str();
		const std::filesystem::path modelDir = outDir / stem;
		const auto generated = gen_model::skybox::generateSkyboxData(preset, args.settings);
		std::filesystem::create_directories(modelDir);
		std::string objRel;
		std::string mtlRel;
		if (args.exportObj) {
			gen_model::writeSkyboxAssets(generated.asset, modelDir, stem);
			objRel = stem + "/" + stem + ".obj";
			mtlRel = stem + "/" + stem + ".mtl";
		} else {
			gen_model::writeTexturePng(generated.asset.texture, modelDir / (stem + ".png"));
		}
		const auto digest = sha256FileHex(modelDir / (stem + ".png"));
		const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		const auto& a = generated.audit;
		std::cout << "[" << (a.passed ? "PASS" : "WARN") << "] " << stem
			<< " seed=" << preset.seed << " arch=" << gen_model::skybox::archetypeName(preset.archetype)
			<< " luma=" << std::fixed << std::setprecision(1) << a.meanLuma
			<< " seam=" << std::setprecision(2) << a.seamDiff << " turn=" << std::setprecision(1) << a.turnDeltaRgb
			<< " spots=" << std::setprecision(3) << a.blackspotPct << "% " << std::setprecision(1) << dt << "s\n";
		return {
			stem, stem + "/" + stem + ".png", objRel, mtlRel,
			preset.seed, preset.paletteName, gen_model::skybox::archetypeName(preset.archetype),
			args.settings.width, args.settings.height, args.settings.exposureScale, args.settings.saturation,
			digest, preset.amberDir, preset.galNormal, a
		};
	}
}

int main(int argc, char** argv) {
	try {
		const CliArgs args = parseArgs(argc, argv);
		const std::filesystem::path outDir(args.outDir);
		const std::vector<BatchItem> items = resolveSeedList(args);
		std::vector<ManifestEntry> entries;
		entries.reserve(items.size());
		int failed = 0;
		for (std::size_t i = 0; i < items.size(); ++i) {
			entries.push_back(processSkyboxItem(i, items[i], args, outDir));
			failed += entries.back().audit.passed ? 0 : 1;
		}
		std::filesystem::create_directories(outDir);
		writeManifest(outDir / "manifest.json", args, entries);
		std::cout << "[MANIFEST] " << (outDir / "manifest.json").string()
			<< " (" << entries.size() << " skyboxes, warnings=" << failed << ")\n";
		return (failed > 0) ? 1 : 0;
	} catch (const std::exception& e) {
		std::cerr << "Error generating skyboxes: " << e.what() << "\n";
		return 1;
	}
}
