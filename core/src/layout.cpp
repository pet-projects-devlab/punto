#include <punto/layout.hpp>

#include "key_table.hpp"
#include "utf8.hpp"

#include <stdexcept>

namespace punto {

namespace {

// Maps a code point of the US column to the Russian character on the same key and level.
char32_t from_us(char32_t c) noexcept {
    for (const auto& key : detail::key_table) {
        if (key.us_plain == c) {
            return key.ru_plain;
        }
        if (key.us_shift == c) {
            return key.ru_shift;
        }
    }
    return c;
}

}  // namespace

Layout other(Layout layout) noexcept {
    return layout == Layout::Us ? Layout::Ru : Layout::Us;
}

std::string convert(std::string_view utf8, Layout source) {
    if (source == Layout::Ru) {
        throw std::logic_error("not implemented");
    }
    std::string out;
    out.reserve(utf8.size() * 2);
    for (std::size_t pos = 0; pos < utf8.size();) {
        const auto d = detail::decode(utf8, pos);
        if (d.valid) {
            detail::encode(from_us(d.code_point), out);
        } else {
            out.push_back(utf8[pos]);
        }
        pos += d.length;
    }
    return out;
}

std::optional<Layout> guess_source(std::string_view /*utf8*/) {
    throw std::logic_error("not implemented");
}

}  // namespace punto
