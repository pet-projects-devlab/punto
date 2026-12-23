#include "hotkeys.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <string>

using namespace punto::ibus;
using punto::Hotkey;
using punto::Modifiers;

namespace {

constexpr std::uint32_t kPause = 0xFF13;
constexpr std::uint32_t kBreak = 0xFF6B;
constexpr std::uint32_t kF12 = 0xFFC9;

std::uint32_t keyval_of(const std::string& name) {
    static const std::map<std::string, std::uint32_t> keys{
        {"Pause", kPause}, {"Break", kBreak}, {"F12", kF12}, {"a", 'a'}, {"k", 'k'}, {"Cyrillic_ka", 0x6CB},
        {"KP_1", 0xFFB1}, {"KP_Add", 0xFFAB}, {"KP_Enter", 0xFF8D}};
    const auto key = keys.find(name);
    return key != keys.end() ? key->second : 0;
}

// The action of a key when only `entry` is configured, for the word.
bool matches(const std::string& entry, std::uint32_t keyval, const Modifiers& held) {
    Hotkeys hotkeys;
    hotkeys.of = {};
    if (const auto accelerator = parse_accelerator(entry, keyval_of)) {
        hotkeys.of[0].push_back(*accelerator);
    }
    return hotkeys.match(keyval, held) == Hotkey::ConvertWord;
}

}  // namespace

TEST_CASE("Accelerators are read") {
    const Modifiers none;
    const Modifiers shift{.shift = true};
    const Modifiers super{.super = true};
    const Modifiers ctrl_shift{.ctrl = true, .shift = true};

    CHECK(matches("Pause", kPause, none));
    CHECK_FALSE(matches("Pause", kPause, shift));
    CHECK(matches("<Control><Shift>Break", kBreak, ctrl_shift));
    CHECK(matches("<primary><SHIFT>Break", kBreak, ctrl_shift));
    CHECK_FALSE(matches("<Control><Shift>Break", kBreak, shift));
    CHECK(matches("<Super>k", 'k', super));
    CHECK(matches("<Super>k", 'K', super));  // with Caps Lock
    CHECK_FALSE(matches("<Super>k", 'k', none));
    CHECK(matches("F12", kF12, none));
    CHECK(matches("<Control>KP_1", 0xFFB1, {.ctrl = true}));
    CHECK(matches("KP_Enter", 0xFF8D, none));

    for (const auto* entry : {"<Shift>", "a", "<Shift>a", "Cyrillic_ka", "KP_1", "<Shift>KP_Add", "<Foo>Pause", "<ShiftPause", "NoSuchKey", ""}) {
        CAPTURE(entry);
        CHECK_FALSE(parse_accelerator(entry, keyval_of));
    }

    SECTION("the defaults, and a key of several actions") {
        Hotkeys hotkeys;
        CHECK(hotkeys.match(kPause, none) == Hotkey::ConvertWord);
        CHECK(hotkeys.match(kPause, shift) == Hotkey::ConvertSelection);
        CHECK(hotkeys.match(kPause, {.alt = true}) == Hotkey::InvertCase);
        CHECK(hotkeys.match(kPause, {.ctrl = true}) == Hotkey::Transliterate);
        CHECK(hotkeys.match(kBreak, {.ctrl = true}) == Hotkey::Transliterate);
        CHECK(hotkeys.match(kPause, ctrl_shift) == Hotkey::NumberToWords);
        CHECK(hotkeys.match(kBreak, ctrl_shift) == Hotkey::NumberToWords);
        CHECK(hotkeys.match(kPause, super) == std::nullopt);
        hotkeys.of[3] = hotkeys.of[2];
        CHECK(hotkeys.match(kPause, {.alt = true}) == Hotkey::InvertCase);
    }
}
