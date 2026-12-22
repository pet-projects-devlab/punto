#pragma once

#include <punto/layout.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace punto {

// Writes the number or money amount in `utf8` in words of the language of `language`; std::nullopt
// when the text is not exactly one readable number. Two digits after `decimal_separator` (empty counts
// as a dot) or after `-` are kopecks or cents. Blanks around the number are kept.
std::optional<std::string> number_to_words(std::string_view utf8, Layout language,
                                           std::string_view decimal_separator = ".");

}  // namespace punto
