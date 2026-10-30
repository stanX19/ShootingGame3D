#include "catch2/catch_amalgamated.hpp"
#include "components/spaceship.hpp"

TEST_CASE("AIMoveControl: Default type is PURSUIT_AVOIDANCE", "[unit][ai]") {
	const spaceship::AIMoveControl control;
	CHECK(control.value == spaceship::AIMoveControl::Type::PURSUIT_AVOIDANCE);
}
