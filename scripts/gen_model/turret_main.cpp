#include "asset_writer.hpp"
#include "turret_generator.hpp"
#include "spaceship_topology.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <vector>

namespace {
	constexpr std::string_view DEFAULT_OUTPUT_ROOT = "../scratch/model-qc/turrets";

	std::string_view archetypeString(gen_model::turret::Archetype archetype) {
		switch (archetype) {
			case gen_model::turret::Archetype::BasicShooter: return "basic_shooter";
			case gen_model::turret::Archetype::HeavyMgRifle: return "heavy_mg_rifle";
			case gen_model::turret::Archetype::LazerDeletor: return "lazer_deletor";
			case gen_model::turret::Archetype::LazerShotgun: return "lazer_shotgun";
			case gen_model::turret::Archetype::Sniper: return "sniper";
			case gen_model::turret::Archetype::BurstSniper: return "burstSniper";
			case gen_model::turret::Archetype::MachineGun: return "machineGun";
			case gen_model::turret::Archetype::Shotgun: return "shotgun";
			case gen_model::turret::Archetype::BigBall: return "bigBall";
			case gen_model::turret::Archetype::LazerBasic: return "lazerBasic";
			case gen_model::turret::Archetype::LazerMachineGun: return "lazerMachineGun";
			case gen_model::turret::Archetype::MissileBasic: return "missileBasic";
			case gen_model::turret::Archetype::Swarm: return "swarm";
			case gen_model::turret::Archetype::Torpedo: return "torpedo";
			case gen_model::turret::Archetype::Nuke: return "nuke";
			case gen_model::turret::Archetype::MissileSniper: return "missileSniper";
			case gen_model::turret::Archetype::Flares: return "flares";
		}
		return "basic_shooter";
	}

	void writeReportJson(const gen_model::turret::GenerationReport& report, const std::filesystem::path& path) {
		std::ofstream out(path);
		if (!out) {
			throw std::runtime_error("Unable to write generation report: " + path.string());
		}
		out << "{\n"
			<< "  \"id\": \"" << report.id << "\",\n"
			<< "  \"archetype\": \"" << archetypeString(report.archetype) << "\",\n"
			<< "  \"vertexCount\": " << report.vertexCount << ",\n"
			<< "  \"triangleCount\": " << report.triangleCount << ",\n"
			<< "  \"boundingRadius\": " << report.boundingRadius << ",\n"
			<< "  \"boundingHeight\": " << report.boundingHeight << ",\n"
			<< "  \"muzzlePosition\": {\"x\": " << report.muzzlePosition.x << ", \"y\": " << report.muzzlePosition.y << ", \"z\": " << report.muzzlePosition.z << "},\n"
			<< "  \"pivotPosition\": {\"x\": " << report.pivotPosition.x << ", \"y\": " << report.pivotPosition.y << ", \"z\": " << report.pivotPosition.z << "}\n"
			<< "}\n";
	}
}

int main(int argc, char* argv[]) {
	try {
		std::filesystem::path outputRoot = DEFAULT_OUTPUT_ROOT;

		for (int i = 1; i < argc; ++i) {
			const std::string_view arg = argv[i];
			if (arg == "--output-dir" && i + 1 < argc) {
				outputRoot = argv[++i];
			} else if (arg[0] != '-') {
				outputRoot = arg;
			}
		}

		std::vector<gen_model::turret::Settings> catalog = {
			gen_model::turret::defaultBasicShooter(),
			gen_model::turret::defaultSniper(),
			gen_model::turret::defaultBurstSniper(),
			gen_model::turret::defaultMachineGun(),
			gen_model::turret::defaultShotgun(),
			gen_model::turret::defaultBigBall(),
			gen_model::turret::defaultLazerBasic(),
			gen_model::turret::defaultLazerMachineGun(),
			gen_model::turret::defaultLazerDeletor(),
			gen_model::turret::defaultLazerShotgun(),
			gen_model::turret::defaultMissileBasic(),
			gen_model::turret::defaultSwarm(),
			gen_model::turret::defaultTorpedo(),
			gen_model::turret::defaultNuke(),
			gen_model::turret::defaultMissileSniper(),
			gen_model::turret::defaultFlares()
		};

		auto basicAlias = gen_model::turret::defaultBasicShooter();
		basicAlias.id = "basic";
		catalog.push_back(basicAlias);

		for (const auto& settings : catalog) {
			const auto generated = gen_model::turret::generate(settings);
			const std::filesystem::path outputDir = outputRoot / settings.id;
			std::filesystem::create_directories(outputDir);

			const std::string basename = "turret_" + settings.id;
			gen_model::writeTurretAssets(generated.asset, outputDir, basename);
			writeReportJson(generated.report, outputDir / "generation_report.json");

			std::cout << "Generated turret [" << settings.id << "] -> " << outputDir.string()
					  << " (" << generated.report.triangleCount << " tris, radius "
					  << generated.report.boundingRadius << ")\n";
		}
		return 0;
	} catch (const std::exception& error) {
		std::cerr << "gen_turrets error: " << error.what() << '\n';
		return 1;
	}
}
