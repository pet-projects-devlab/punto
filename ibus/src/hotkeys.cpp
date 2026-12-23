#include "hotkeys.hpp"

#include <algorithm>
#include <cstddef>

namespace punto::ibus {

namespace {

constexpr std::uint32_t kPause = 0xFF13;
constexpr std::uint32_t kBreak = 0xFF6B;

std::string lower(std::string_view name) {
    std::string result(name);
    std::ranges::transform(result, result.begin(),
                           [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return result;
}

std::uint32_t without_case(std::uint32_t keyval) {
    return keyval >= 'A' && keyval <= 'Z' ? keyval - 'A' + 'a' : keyval;
}

// Holds the modifier with this name; false when there is none.
bool hold(Modifiers& held, std::string_view modifier) {
    const auto name = lower(modifier);
    if (name == "shift") {
        held.shift = true;
    } else if (name == "control" || name == "ctrl" || name == "primary") {
        held.ctrl = true;
    } else if (name == "alt") {
        held.alt = true;
    } else if (name == "super") {
        held.super = true;
    } else {
        return false;
    }
    return true;
}

// The special keys lie between the letters and the symbols made from Unicode. Of them only the space, the
// signs, the digits and the equals sign of the keypad type text.
bool types_text(std::uint32_t keyval) {
    return keyval < 0xFE00 || keyval >= 0x01000000 || keyval == 0xFF80 || (keyval >= 0xFFAA && keyval <= 0xFFB9) ||
           keyval == 0xFFBD;
}

}  // namespace

std::optional<Accelerator> parse_accelerator(std::string_view entry,
                                             const std::function<std::uint32_t(const std::string&)>& keyval_of) {
    Accelerator result;
    while (entry.starts_with('<')) {
        const auto end = entry.find('>');
        if (end == std::string_view::npos || !hold(result.held, entry.substr(1, end - 1))) {
            return std::nullopt;
        }
        entry.remove_prefix(end + 1);
    }
    result.keyval = entry.empty() ? 0 : keyval_of(std::string(entry));
    const bool shortcut = result.held.ctrl || result.held.alt || result.held.super;
    if (result.keyval == 0 || (types_text(result.keyval) && !shortcut)) {
        return std::nullopt;
    }
    return result;
}

Hotkeys::Hotkeys() {
    constexpr Modifiers ctrl{.ctrl = true};
    constexpr Modifiers ctrl_shift{.ctrl = true, .shift = true};
    of = {{{{kPause, {}}},
           {{kPause, {.shift = true}}},
           {{kPause, {.alt = true}}},
           {{kPause, ctrl}, {kBreak, ctrl}},
           {{kPause, ctrl_shift}, {kBreak, ctrl_shift}}}};
}

std::optional<Hotkey> Hotkeys::match(std::uint32_t keyval, const Modifiers& held) const {
    for (std::size_t action = 0; action < of.size(); ++action) {
        const bool matches = std::ranges::any_of(of[action], [&](const Accelerator& hotkey) {
            return without_case(hotkey.keyval) == without_case(keyval) && hotkey.held.ctrl == held.ctrl &&
                   hotkey.held.alt == held.alt && hotkey.held.shift == held.shift && hotkey.held.super == held.super;
        });
        if (matches) {
            return static_cast<Hotkey>(action);
        }
    }
    return std::nullopt;
}

}  // namespace punto::ibus
