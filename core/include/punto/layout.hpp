#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace punto {

// Keyboard layouts known to the core: xkb `us` and xkb `ru` (default `winkeys` variant).
enum class Layout { Us, Ru };

// Returns the other of the two layouts.
Layout other(Layout layout) noexcept;

// Converts UTF-8 text typed in `source` to the characters on the same keys of the other layout.
// Characters outside the source layout and invalid UTF-8 bytes are copied unchanged.
std::string convert(std::string_view utf8, Layout source);

// Guesses the layout a UTF-8 text was typed in by simple majority of basic Latin and Russian
// letters; std::nullopt on a tie (including text without such letters).
std::optional<Layout> guess_source(std::string_view utf8);

}  // namespace punto
