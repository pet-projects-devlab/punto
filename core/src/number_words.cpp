#include <punto/number_words.hpp>

namespace punto {

std::optional<std::string> number_to_words(std::string_view /*utf8*/, Layout /*language*/,
                                           std::string_view /*decimal_separator*/) {
    return std::nullopt;
}

}  // namespace punto
