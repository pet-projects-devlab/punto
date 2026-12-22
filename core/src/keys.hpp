#pragma once

#include <cstdint>

namespace punto::detail {

// Modifier and lock keys: Shift, Control, Caps/Shift Lock, Meta, Alt, Super, Hyper (0xFFE1-0xFFEE),
// ISO lock and level-shift keys (0xFE01-0xFE0F), Mode_switch, Num_Lock and Scroll_Lock.
constexpr bool is_modifier_or_lock(std::uint32_t keysym) noexcept {
    return (keysym >= 0xFFE1 && keysym <= 0xFFEE) || (keysym >= 0xFE01 && keysym <= 0xFE0F) ||
           keysym == 0xFF7E || keysym == 0xFF7F || keysym == 0xFF14;
}

}  // namespace punto::detail
