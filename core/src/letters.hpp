#pragma once

namespace punto::detail {

// Basic Latin letters a-z, A-Z.
constexpr bool is_latin(char32_t c) noexcept {
    return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z');
}

// Letters of the Russian alphabet, including ё and Ё.
constexpr bool is_russian(char32_t c) noexcept {
    return (c >= U'а' && c <= U'я') || (c >= U'А' && c <= U'Я') || c == U'ё' || c == U'Ё';
}

constexpr bool is_letter(char32_t c) noexcept {
    return is_latin(c) || is_russian(c);
}

// The functions below expect a letter in the sense of is_letter().

constexpr bool is_upper(char32_t c) noexcept {
    return (c >= U'A' && c <= U'Z') || (c >= U'А' && c <= U'Я') || c == U'Ё';
}

constexpr char32_t swap_case(char32_t c) noexcept {
    const char32_t distance = c == U'ё' || c == U'Ё' ? U'ё' - U'Ё' : U'a' - U'A';
    return is_upper(c) ? c + distance : c - distance;
}

}  // namespace punto::detail
