#include <catch2/catch_test_macros.hpp>

#include <punto/last_word.hpp>

#include <optional>
#include <string>

using punto::LastWord;
using punto::Layout;

TEST_CASE("Typed word is replaced by its conversion") {
    LastWord tracker;
    tracker.type("gh");
    tracker.type("bdtn");
    const auto result = tracker.convert(Layout::Us);
    REQUIRE(result);
    CHECK(result->erase == 6);
    CHECK(result->insert == "привет");
}

TEST_CASE("Punctuation keys belong to the word") {
    LastWord tracker;
    tracker.type("ghbdtn,");
    const auto result = tracker.convert(Layout::Us);
    REQUIRE(result);
    CHECK(result->erase == 7);
    CHECK(result->insert == "приветб");
}

TEST_CASE("Invalid byte counts as one character") {
    LastWord tracker;
    tracker.type("g");
    tracker.type(std::string{"\xFF"});
    const auto result = tracker.convert(Layout::Us);
    REQUIRE(result);
    CHECK(result->erase == 2);
    CHECK(result->insert == std::string{"п\xFF"});
}

TEST_CASE("Spaces after the word are kept") {
    LastWord tracker;
    tracker.type("ghbdtn  ");
    const auto result = tracker.convert(Layout::Us);
    REQUIRE(result);
    CHECK(result->erase == 8);
    CHECK(result->insert == "привет  ");
}

TEST_CASE("A new word replaces the previous one") {
    LastWord tracker;
    tracker.type("ghbdtn rfr");
    const auto result = tracker.convert(Layout::Us);
    REQUIRE(result);
    CHECK(result->erase == 3);
    CHECK(result->insert == "как");
}

TEST_CASE("Fresh tracker has nothing to convert") {
    LastWord tracker;
    CHECK(tracker.convert(Layout::Us) == std::nullopt);
}

TEST_CASE("Only spaces give nothing to convert") {
    LastWord tracker;
    tracker.type("   ");
    CHECK(tracker.convert(Layout::Us) == std::nullopt);
}

TEST_CASE("Second conversion restores the original") {
    LastWord tracker;
    tracker.type("ghbdtn, ");
    const auto first = tracker.convert(Layout::Us);
    REQUIRE(first);
    CHECK(first->erase == 8);
    CHECK(first->insert == "приветб ");
    const auto second = tracker.convert(Layout::Ru);
    REQUIRE(second);
    CHECK(second->erase == 8);
    CHECK(second->insert == "ghbdtn, ");
}

TEST_CASE("Typing after a conversion continues the word") {
    LastWord tracker;
    tracker.type("ghbdtn,");
    REQUIRE(tracker.convert(Layout::Us));
    tracker.type("ы");
    const auto result = tracker.convert(Layout::Ru);
    REQUIRE(result);
    CHECK(result->erase == 8);
    CHECK(result->insert == "ghbdtn,s");
}

TEST_CASE("Backspace removes a trailing space first") {
    LastWord tracker;
    tracker.type("ghbdtn ");
    tracker.backspace();
    const auto result = tracker.convert(Layout::Us);
    REQUIRE(result);
    CHECK(result->erase == 6);
    CHECK(result->insert == "привет");
}

TEST_CASE("Backspace removes the last character of the word") {
    LastWord tracker;
    tracker.type("руддщщ");
    tracker.backspace();
    const auto result = tracker.convert(Layout::Ru);
    REQUIRE(result);
    CHECK(result->erase == 5);
    CHECK(result->insert == "hello");
}

TEST_CASE("Backspace past the start empties the word") {
    LastWord tracker;
    tracker.type("ab");
    tracker.backspace();
    tracker.backspace();
    tracker.backspace();
    tracker.type("gh");
    const auto result = tracker.convert(Layout::Us);
    REQUIRE(result);
    CHECK(result->erase == 2);
    CHECK(result->insert == "пр");
}

TEST_CASE("Reset forgets the word") {
    LastWord tracker;
    tracker.type("ghbdtn");
    tracker.reset();
    CHECK(tracker.convert(Layout::Us) == std::nullopt);
}

TEST_CASE("Control character starts over") {
    LastWord tracker;
    tracker.type("abc\ngh");
    const auto result = tracker.convert(Layout::Us);
    REQUIRE(result);
    CHECK(result->erase == 2);
    CHECK(result->insert == "пр");
}
