#pragma once

#include <punto/layout.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace punto {

// What an adapter does to the input field to convert the last word: erase `erase` characters (Unicode
// code points; an invalid UTF-8 byte counts as one) left of the cursor, then insert `insert`.
struct Replacement {
    std::size_t erase = 0;
    std::string insert;
};

// Follows the text typed into one input field: the last word (delimited by U+0020 only) and the spaces
// typed after it. One instance per input field; not thread-safe.
class LastWord {
public:
    // Appends typed UTF-8 text. A space after a word is kept as a trailing space; the first non-space
    // after trailing spaces starts a new word; a control character (U+0000-U+001F, U+007F) resets.
    void type(std::string_view utf8);

    // Removes the last tracked character: a trailing space first, then the last character of the word.
    void backspace();

    // Forgets the tracked text.
    void reset();

    // Returns the replacement converting the last word from `current` to the other layout, keeping the
    // trailing spaces, and tracks the converted word; std::nullopt when no word is tracked.
    [[nodiscard]] std::optional<Replacement> convert(Layout current);

private:
    std::string word_;
    std::size_t trailing_ = 0;
};

}  // namespace punto
