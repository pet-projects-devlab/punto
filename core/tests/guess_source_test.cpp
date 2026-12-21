#include <catch2/catch_test_macros.hpp>

#include <punto/layout.hpp>

#include <optional>
#include <string>

using punto::guess_source;
using punto::Layout;

TEST_CASE("Latin majority guesses US") {
    CHECK(guess_source("ghbdtn") == Layout::Us);
}

TEST_CASE("Russian majority guesses Russian") {
    CHECK(guess_source("руддщ") == Layout::Ru);
    CHECK(guess_source("ёЁж wo") == Layout::Ru);
}

TEST_CASE("Tie gives no guess") {
    CHECK(guess_source("ab вг") == std::nullopt);
}

TEST_CASE("Text without letters gives no guess") {
    CHECK(guess_source(",.;' 123") == std::nullopt);
    CHECK(guess_source("") == std::nullopt);
    CHECK(guess_source(std::string{"\xFF"}) == std::nullopt);
}

TEST_CASE("Only basic Latin and Russian letters are counted") {
    CHECK(guess_source("іїєґ ab") == Layout::Us);
    CHECK(guess_source("üüü я") == Layout::Ru);
}
