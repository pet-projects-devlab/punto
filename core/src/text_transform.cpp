#include <punto/text_transform.hpp>

#include <punto/layout.hpp>

#include "letters.hpp"
#include "utf8.hpp"

#include <cstddef>
#include <vector>

namespace punto {

namespace {

// One decoded character of the text and its original bytes.
struct Symbol {
    char32_t code_point;
    std::string_view bytes;
    bool letter;
};

std::vector<Symbol> split(std::string_view utf8) {
    std::vector<Symbol> symbols;
    symbols.reserve(utf8.size());
    for (std::size_t pos = 0; pos < utf8.size();) {
        const auto d = detail::decode(utf8, pos);
        symbols.push_back({d.code_point, utf8.substr(pos, d.length),
                           d.valid && detail::is_letter(d.code_point)});
        pos += d.length;
    }
    return symbols;
}

char32_t to_lower(char32_t letter) noexcept {
    return detail::is_upper(letter) ? detail::swap_case(letter) : letter;
}

// A replacement of the lower-case letters `from` by the lower-case text `to`.
struct Rule {
    std::u32string_view from;
    std::u32string_view to;
};

constexpr Rule to_latin[] = {
    {U"а", U"a"},  {U"б", U"b"},  {U"в", U"v"},  {U"г", U"g"},  {U"д", U"d"},  {U"е", U"e"},
    {U"ё", U"yo"}, {U"ж", U"zh"}, {U"з", U"z"},  {U"и", U"i"},  {U"й", U"y"},  {U"к", U"k"},
    {U"л", U"l"},  {U"м", U"m"},  {U"н", U"n"},  {U"о", U"o"},  {U"п", U"p"},  {U"р", U"r"},
    {U"с", U"s"},  {U"т", U"t"},  {U"у", U"u"},  {U"ф", U"f"},  {U"х", U"kh"}, {U"ц", U"ts"},
    {U"ч", U"ch"}, {U"ш", U"sh"}, {U"щ", U"shch"}, {U"ъ", U""}, {U"ы", U"y"},  {U"ь", U""},
    {U"э", U"e"},  {U"ю", U"yu"}, {U"я", U"ya"},
};

// The first match wins, so longer combinations come first. `y` after a consonant is handled in
// find_rule().
constexpr Rule to_russian[] = {
    {U"shch", U"щ"}, {U"zh", U"ж"}, {U"kh", U"х"}, {U"ts", U"ц"}, {U"ch", U"ч"}, {U"sh", U"ш"},
    {U"yo", U"ё"},   {U"yu", U"ю"}, {U"ya", U"я"}, {U"a", U"а"},  {U"b", U"б"},  {U"c", U"к"},
    {U"d", U"д"},    {U"e", U"е"},  {U"f", U"ф"},  {U"g", U"г"},  {U"h", U"х"},  {U"i", U"и"},
    {U"j", U"дж"},   {U"k", U"к"},  {U"l", U"л"},  {U"m", U"м"},  {U"n", U"н"},  {U"o", U"о"},
    {U"p", U"п"},    {U"q", U"к"},  {U"r", U"р"},  {U"s", U"с"},  {U"t", U"т"},  {U"u", U"у"},
    {U"v", U"в"},    {U"w", U"в"},  {U"x", U"кс"}, {U"y", U"й"},  {U"z", U"з"},
};
constexpr Rule y_after_consonant{U"y", U"ы"};

bool is_latin_consonant(const Symbol& symbol) noexcept {
    return symbol.letter && detail::is_latin(symbol.code_point) &&
           std::u32string_view(U"aeiouy").find(to_lower(symbol.code_point)) ==
               std::u32string_view::npos;
}

bool matches(const std::vector<Symbol>& text, std::size_t pos, std::u32string_view from) noexcept {
    if (from.size() > text.size() - pos) {
        return false;
    }
    for (std::size_t i = 0; i < from.size(); ++i) {
        const auto& symbol = text[pos + i];
        if (!symbol.letter || to_lower(symbol.code_point) != from[i]) {
            return false;
        }
    }
    return true;
}

// Returns the rule for the text at `pos`, or nullptr when the character there is kept.
const Rule* find_rule(const std::vector<Symbol>& text, std::size_t pos,
                      bool latin_target) noexcept {
    if (latin_target) {
        for (const auto& rule : to_latin) {
            if (matches(text, pos, rule.from)) {
                return &rule;
            }
        }
        return nullptr;
    }
    for (const auto& rule : to_russian) {
        if (matches(text, pos, rule.from)) {
            const bool after_consonant = pos > 0 && is_latin_consonant(text[pos - 1]);
            return rule.from == U"y" && after_consonant ? &y_after_consonant : &rule;
        }
    }
    return nullptr;
}

// Whether the word starting at `pos` has at least two letters, all of them upper-case.
bool is_all_caps_word(const std::vector<Symbol>& text, std::size_t pos) noexcept {
    std::size_t end = pos;
    for (; end < text.size() && text[end].letter; ++end) {
        if (!detail::is_upper(text[end].code_point)) {
            return false;
        }
    }
    return end - pos >= 2;
}

}  // namespace

std::string invert_case(std::string_view utf8) {
    std::string out;
    out.reserve(utf8.size());
    for (const auto& symbol : split(utf8)) {
        if (symbol.letter) {
            detail::encode(detail::swap_case(symbol.code_point), out);
        } else {
            out.append(symbol.bytes);
        }
    }
    return out;
}

std::string transliterate(std::string_view utf8) {
    const auto text = split(utf8);
    const bool latin_target = guess_source(utf8) != Layout::Us;
    std::string out;
    out.reserve(utf8.size() * 2);
    bool all_caps = false;
    for (std::size_t pos = 0; pos < text.size();) {
        if (pos == 0 || !text[pos - 1].letter) {
            all_caps = is_all_caps_word(text, pos);
        }
        const auto* rule = find_rule(text, pos, latin_target);
        if (rule == nullptr) {
            out.append(text[pos].bytes);
            ++pos;
            continue;
        }
        bool upper = detail::is_upper(text[pos].code_point);
        for (const char32_t c : rule->to) {
            detail::encode(upper ? detail::swap_case(c) : c, out);
            upper = upper && all_caps;
        }
        pos += rule->from.size();
    }
    return out;
}

}  // namespace punto
