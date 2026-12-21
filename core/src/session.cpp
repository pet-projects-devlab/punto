#include <punto/session.hpp>

#include <utility>

namespace punto {

namespace {

constexpr std::uint32_t kBackSpace = 0xFF08;

// Modifier and lock keys: Shift, Control, Caps/Shift Lock, Meta, Alt, Super, Hyper (0xFFE1-0xFFEE),
// ISO lock and level-shift keys (0xFE01-0xFE0F), Mode_switch, Num_Lock and Scroll_Lock.
bool is_modifier_or_lock(std::uint32_t keysym) noexcept {
    return (keysym >= 0xFFE1 && keysym <= 0xFFEE) || (keysym >= 0xFE01 && keysym <= 0xFE0F) ||
           keysym == 0xFF7E || keysym == 0xFF7F || keysym == 0xFF14;
}

}  // namespace

void Session::key(const KeyInput& input) {
    if (is_modifier_or_lock(input.keysym)) {
        return;
    }
    if (input.ctrl || input.alt || input.super) {
        word_.reset();
    } else if (input.keysym == kBackSpace) {
        word_.backspace();
    } else if (!input.text.empty()) {
        word_.type(input.text);
    } else {
        word_.reset();
    }
}

void Session::commit(std::string_view utf8) {
    word_.type(utf8);
}

void Session::reset() {
    word_.reset();
}

Command Session::convert(Layout current) {
    auto replacement = word_.convert(current);
    if (!replacement) {
        return Command{0, std::string{}, other(current)};
    }
    return Command{replacement->erase, std::move(replacement->insert), other(current)};
}

}  // namespace punto
