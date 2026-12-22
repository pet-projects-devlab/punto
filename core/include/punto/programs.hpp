#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace punto {

// Whether two program names mean the same program: equal, ignoring the case of Latin letters and outer
// spaces, or one is a dotted name of three or more parts whose last part is the other, not dotted, name
// (`org.kde.kate` and `kate`: the names of one program on Wayland and X11). A blank name matches nothing.
[[nodiscard]] bool same_program(std::string_view a, std::string_view b);

// Whether an entry of `list` means `program`.
[[nodiscard]] bool is_listed(const std::vector<std::string>& list, std::string_view program);

}  // namespace punto
