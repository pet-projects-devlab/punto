#include <punto/last_word.hpp>

#include "utf8.hpp"

namespace punto {
namespace {

// Number of code points in `text`, an invalid byte counting as one.
std::size_t count_code_points(std::string_view text) noexcept {
    std::size_t count = 0;
    for (std::size_t pos = 0; pos < text.size(); pos += detail::decode(text, pos).length) {
        ++count;
    }
    return count;
}

}  // namespace

void LastWord::type(std::string_view utf8) {
    for (const char byte : utf8) {
        if (byte == ' ') {
            if (!word_.empty()) {
                ++trailing_;
            }
            continue;
        }
        if (trailing_ > 0) {
            word_.clear();
            trailing_ = 0;
        }
        word_ += byte;
    }
}

void LastWord::backspace() {
    if (trailing_ > 0) {
        --trailing_;
        return;
    }
    // Scan forward to find where the last code point (or invalid byte) starts.
    std::size_t last = 0;
    for (std::size_t pos = 0; pos < word_.size(); pos += detail::decode(word_, pos).length) {
        last = pos;
    }
    word_.erase(last);
}

void LastWord::reset() {}

std::optional<Replacement> LastWord::convert(Layout current) {
    if (word_.empty()) {
        return std::nullopt;
    }
    const std::size_t erase = count_code_points(word_) + trailing_;
    word_ = punto::convert(word_, current);
    return Replacement{erase, word_ + std::string(trailing_, ' ')};
}

}  // namespace punto
