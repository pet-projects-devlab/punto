#include <catch2/catch_test_macros.hpp>

#include <punto/programs.hpp>

using punto::is_listed;
using punto::same_program;

TEST_CASE("Letter case and outer spaces are ignored") {
    CHECK(is_listed({"firefox", " Kate "}, "kate"));
    CHECK(is_listed({"kate"}, "\tKATE "));
}

TEST_CASE("Short name and dotted name match") {
    CHECK(is_listed({"kate"}, "org.kde.kate"));
    CHECK(is_listed({"org.mozilla.firefox"}, "firefox"));
    CHECK(is_listed({" org.kde.Kate "}, "kate"));
}

TEST_CASE("Different programs do not match") {
    CHECK(same_program("org.kde.konsole", "org.kde.konsole"));
    CHECK_FALSE(same_program("org.kde.konsole", "com.example.konsole"));
    CHECK_FALSE(same_program("kate", "kate-beta"));
    CHECK_FALSE(same_program("bin", "soffice.bin"));
    // Not a dotted name: a part is empty.
    CHECK_FALSE(same_program("kate", "org..kate"));
    CHECK_FALSE(same_program("kate", ".org.kate"));
}

TEST_CASE("Program without a name is never listed") {
    const std::vector<std::string> list{"", "  ", "kate"};
    CHECK(is_listed(list, "kate"));
    CHECK_FALSE(is_listed(list, ""));
    CHECK_FALSE(is_listed(list, " "));
}
