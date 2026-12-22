#include <punto/session.hpp>

#include "keys.hpp"

#include <utility>

namespace punto {

namespace {

constexpr std::uint32_t kBackSpace = 0xFF08;

}  // namespace

void Session::key(const KeyInput& input) {
    if (detail::is_modifier_or_lock(input.keysym)) {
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
