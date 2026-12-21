#include <punto/layout.hpp>

#include "key_table.hpp"
#include "utf8.hpp"

#include <cstddef>

namespace punto {

namespace {

// Maps a code point of the source layout's column to the character on the same key and level of
// the other layout; any other code point is returned unchanged.
char32_t map_key(char32_t c, Layout source) noexcept {
    for (const auto& key : detail::key_table) {
        const bool from_us = source == Layout::Us;
        const char32_t plain = from_us ? key.us_plain : key.ru_plain;
        const char32_t shift = from_us ? key.us_shift : key.ru_shift;
        if (plain == c) {
            return from_us ? key.ru_plain : key.us_plain;
        }
        if (shift == c) {
            return from_us ? key.ru_shift : key.us_shift;
        }
    }
    return c;
}

}  // namespace

Layout other(Layout layout) noexcept {
    return layout == Layout::Us ? Layout::Ru : Layout::Us;
}

std::string convert(std::string_view utf8, Layout source) {
    std::string out;
    out.reserve(utf8.size() * 2);
    for (std::size_t pos = 0; pos < utf8.size();) {
        const auto d = detail::decode(utf8, pos);
        if (d.valid) {
            detail::encode(map_key(d.code_point, source), out);
        } else {
            out.push_back(utf8[pos]);
        }
        pos += d.length;
    }
    return out;
}

std::optional<Layout> guess_source(std::string_view utf8) {
    std::size_t latin = 0;
    std::size_t russian = 0;
    for (std::size_t pos = 0; pos < utf8.size();) {
        const auto d = detail::decode(utf8, pos);
        pos += d.length;
        if (!d.valid) {
            continue;
        }
        const char32_t c = d.code_point;
        if ((c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z')) {
            ++latin;
        } else if ((c >= U'а' && c <= U'я') || (c >= U'А' && c <= U'Я') || c == U'ё' ||
                   c == U'Ё') {
            ++russian;
        }
    }
    if (latin > russian) {
        return Layout::Us;
    }
    if (russian > latin) {
        return Layout::Ru;
    }
    return std::nullopt;
}

}  // namespace punto
