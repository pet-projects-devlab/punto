#pragma once

#include <punto/controller.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace punto::ibus {

// A key with the modifiers that have to be held, no others.
struct Accelerator {
    std::uint32_t keyval = 0;
    Modifiers held;
};

// Reads an accelerator as GTK writes it, e.g. `<Control><Shift>Pause`. `keyval_of` gives the key symbol of a
// name, 0 for an unknown one. Nothing for an entry that cannot be read or would take away a key that types.
std::optional<Accelerator> parse_accelerator(std::string_view entry,
                                             const std::function<std::uint32_t(const std::string&)>& keyval_of);

// The accelerators of each action, by default those of the settings schema.
struct Hotkeys {
    Hotkeys();

    // In the order of `Hotkey`, which is also the order of precedence.
    std::array<std::vector<Accelerator>, 5> of;

    // Latin letters match without letter case.
    [[nodiscard]] std::optional<Hotkey> match(std::uint32_t keyval, const Modifiers& held) const;
};

}  // namespace punto::ibus
