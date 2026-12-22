#include <punto/number_words.hpp>

#include <punto/text_transform.hpp>

#include "utf8.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace punto {

namespace {

// Longest whole part: 999 999 999 999. Longer ones are refused before they become an integer.
constexpr std::size_t kMaxDigits = 12;

// A noun after a numeral: `рубль`, `рубля`, `рублей`. English uses `one` and `many`.
struct Noun {
    std::string_view one;
    std::string_view few;
    std::string_view many;
};

constexpr std::array<std::string_view, 20> kRuUnits{
    "",       "один",        "два",        "три",        "четыре",       "пять",       "шесть",
    "семь",   "восемь",      "девять",     "десять",     "одиннадцать",  "двенадцать", "тринадцать",
    "четырнадцать", "пятнадцать", "шестнадцать", "семнадцать", "восемнадцать", "девятнадцать"};
constexpr std::array<std::string_view, 10> kRuTens{
    "", "", "двадцать", "тридцать", "сорок", "пятьдесят", "шестьдесят", "семьдесят", "восемьдесят", "девяносто"};
constexpr std::array<std::string_view, 10> kRuHundreds{"",        "сто",      "двести",  "триста",    "четыреста",
                                                       "пятьсот", "шестьсот", "семьсот", "восемьсот", "девятьсот"};

constexpr std::array<std::string_view, 20> kEnUnits{
    "",      "one",    "two",    "three",    "four",     "five",    "six",     "seven",     "eight",    "nine",
    "ten",   "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
constexpr std::array<std::string_view, 10> kEnTens{
    "", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};

// A group of three digits: its value and its name in both languages.
struct Scale {
    std::uint64_t value;
    Noun russian;
    std::string_view english;
};
constexpr std::array<Scale, 4> kScales{{
    {1'000'000'000, {"миллиард", "миллиарда", "миллиардов"}, "billion"},
    {1'000'000, {"миллион", "миллиона", "миллионов"}, "million"},
    {1'000, {"тысяча", "тысячи", "тысяч"}, "thousand"},
    {1, {}, ""},
}};

void append_word(std::string& out, std::string_view word) {
    if (word.empty()) {
        return;
    }
    if (!out.empty()) {
        out += ' ';
    }
    out += word;
}

// The form of `noun` after the number `n` in Russian.
std::string_view russian_form(const Noun& noun, std::uint64_t n) noexcept {
    const auto units = n % 10;
    if (n % 100 / 10 == 1 || units == 0 || units > 4) {
        return noun.many;
    }
    return units == 1 ? noun.one : noun.few;
}

// Appends the number `n` from 1 to 999.
void append_russian_group(std::string& out, std::size_t n, bool feminine) {
    append_word(out, kRuHundreds[n / 100]);
    n %= 100;
    if (n >= 20) {
        append_word(out, kRuTens[n / 10]);
        n %= 10;
    }
    if (feminine && (n == 1 || n == 2)) {
        append_word(out, n == 1 ? "одна" : "две");
    } else {
        append_word(out, kRuUnits[n]);
    }
}

void append_english_group(std::string& out, std::size_t n) {
    if (n >= 100) {
        append_word(out, kEnUnits[n / 100]);
        append_word(out, "hundred");
        n %= 100;
    }
    if (n < 20) {
        append_word(out, kEnUnits[n]);
        return;
    }
    append_word(out, kEnTens[n / 10]);
    if (n % 10 != 0) {
        out += '-';
        out += kEnUnits[n % 10];
    }
}

// The whole number `n` in lower-case words.
std::string whole_number(std::uint64_t n, Layout language) {
    const bool russian = language == Layout::Ru;
    if (n == 0) {
        return russian ? "ноль" : "zero";
    }
    std::string out;
    for (const auto& scale : kScales) {
        const auto group = static_cast<std::size_t>(n / scale.value % 1000);
        if (group == 0) {
            continue;
        }
        if (russian) {
            append_russian_group(out, group, scale.value == 1000);
            append_word(out, russian_form(scale.russian, group));
        } else {
            append_english_group(out, group);
            append_word(out, scale.english);
        }
    }
    return out;
}

bool all_digits(std::string_view text) noexcept {
    return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// Upper-cases the first letter of the lower-case `text`.
std::string capitalised(const std::string& text) {
    const auto first = detail::decode(text, 0).length;
    return invert_case(text.substr(0, first)) + text.substr(first);
}

}  // namespace

std::optional<std::string> number_to_words(std::string_view utf8, Layout language,
                                           std::string_view /*decimal_separator*/) {
    if (!all_digits(utf8) || utf8.size() > kMaxDigits) {
        return std::nullopt;
    }
    std::uint64_t whole = 0;
    for (const char digit : utf8) {
        whole = whole * 10 + static_cast<std::uint64_t>(digit - '0');
    }
    return capitalised(whole_number(whole, language));
}

}  // namespace punto
