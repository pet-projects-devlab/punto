#include <catch2/catch_test_macros.hpp>

#include <punto/layout.hpp>

#include <string>

using punto::convert;
using punto::Layout;

TEST_CASE("Ghbdtn becomes privet") {
    CHECK(convert("ghbdtn", Layout::Us) == "привет");
}

TEST_CASE("Shifted US keys give shifted Russian characters") {
    CHECK(convert("Ghbdtn", Layout::Us) == "Привет");
    CHECK(convert("<>{}:\"~", Layout::Us) == "БЮХЪЖЭЁ");
}

TEST_CASE("US punctuation keys give Russian letters") {
    CHECK(convert(",.;'[]`", Layout::Us) == "бюжэхъё");
}

TEST_CASE("Unmapped characters are kept") {
    CHECK(convert("ghbdtn мир 😀\t", Layout::Us) == "привет мир 😀\t");
}
