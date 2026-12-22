#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace punto::detail {

// Result of decoding one UTF-8 sequence (strict: no overlong forms, surrogates or values above
// U+10FFFF).
// When `valid` is false, `length` is 1 and the byte at the decoding position must be copied unchanged.
struct Decoded {
    char32_t code_point;
    std::size_t length;
    bool valid;
};

// Decodes the sequence starting at `pos` (pos < text.size()).
Decoded decode(std::string_view text, std::size_t pos) noexcept;

// Appends the UTF-8 encoding of `code_point` to `out`.
void encode(char32_t code_point, std::string& out);

// Number of code points in `text`, an invalid byte counting as one.
std::size_t count_code_points(std::string_view text) noexcept;

}  // namespace punto::detail
