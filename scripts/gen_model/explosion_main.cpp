#include "explosion_generator.hpp"
#include "asset_writer.hpp"
#include <iostream>

int main() {
	try {
		const auto asset = gen_model::explosion::generate();
		const std::filesystem::path outputDir = "assets/Models/explosion";
		std::filesystem::create_directories(outputDir);
		gen_model::writeModelAssets(asset, outputDir, "explosion");
		std::cout << "Successfully generated explosion OBJ at " << (outputDir / "explosion.obj").string() << std::endl;
		return 0;
	} catch (const std::exception &e) {
		std::cerr << "Error generating explosion OBJ: " << e.what() << std::endl;
		return 1;
	}
}
