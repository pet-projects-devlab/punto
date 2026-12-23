#include "hotkeys.hpp"

namespace punto::ibus {

std::optional<Accelerator> parse_accelerator(std::string_view,
                                             const std::function<std::uint32_t(const std::string&)>&) {
    return std::nullopt;
}

Hotkeys::Hotkeys() = default;

std::optional<Hotkey> Hotkeys::match(std::uint32_t, const Modifiers&) const {
    return std::nullopt;
}

}  // namespace punto::ibus
