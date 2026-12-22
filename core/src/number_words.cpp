#include <punto/number_words.hpp>

#include "letters.hpp"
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

// The currencies and the names of their units.
struct Currency {
    Noun russian;
    Noun russian_small;
    Noun english;
    Noun english_small;
};
constexpr Currency kRub{{"рубль", "рубля", "рублей"},
                        {"копейка", "копейки", "копеек"},
                        {"ruble", "", "rubles"},
                        {"kopeck", "", "kopecks"}};
constexpr Currency kUsd{{"доллар", "доллара", "долларов"},
                        {"цент", "цента", "центов"},
                        {"dollar", "", "dollars"},
                        {"cent", "", "cents"}};

// A currency mark in lower case; every mark may stand after the number, some also before it.
struct Mark {
    std::string_view text;
    const Currency* currency;
    bool before = false;
};
constexpr std::array<Mark, 22> kMarks{{
    {"₽", &kRub, true},  {"rub", &kRub, true}, {"р", &kRub},       {"р.", &kRub},       {"руб", &kRub},
    {"руб.", &kRub},     {"рубль", &kRub},     {"рубля", &kRub},   {"рублей", &kRub},   {"ruble", &kRub},
    {"rubles", &kRub},   {"rouble", &kRub},    {"roubles", &kRub}, {"$", &kUsd, true},  {"usd", &kUsd, true},
    {"долл", &kUsd},     {"долл.", &kUsd},     {"доллар", &kUsd},  {"доллара", &kUsd},  {"долларов", &kUsd},
    {"dollar", &kUsd},   {"dollars", &kUsd},
}};

constexpr std::array<std::string_view, 4> kSpaces{" ", "\u00A0", "\u2009", "\u202F"};

// What a readable text says: the whole part, the two decimal digits (empty when there are none) and the
// currency (nullptr when the text names none).
struct Amount {
    std::uint64_t whole = 0;
    std::string_view cents;
    const Currency* currency = nullptr;
};

bool is_digit(char c) noexcept {
    return c >= '0' && c <= '9';
}

// Length of the space `text` starts with; 0 when it starts with something else.
std::size_t leading_space(std::string_view text) noexcept {
    const auto* space = std::find_if(kSpaces.begin(), kSpaces.end(),
                                     [&](std::string_view s) { return text.starts_with(s); });
    return space != kSpaces.end() ? space->size() : 0;
}

std::size_t trailing_space(std::string_view text) noexcept {
    const auto* space =
        std::find_if(kSpaces.begin(), kSpaces.end(), [&](std::string_view s) { return text.ends_with(s); });
    return space != kSpaces.end() ? space->size() : 0;
}

bool is_line_blank(char c) noexcept {
    return c == '\t' || c == '\n';
}

// `text` without the spaces, tabs and line feeds around it.
std::string_view trimmed(std::string_view text) noexcept {
    while (!text.empty()) {
        const auto length = is_line_blank(text.front()) ? 1 : leading_space(text);
        if (length == 0) {
            break;
        }
        text.remove_prefix(length);
    }
    while (!text.empty()) {
        const auto length = is_line_blank(text.back()) ? 1 : trailing_space(text);
        if (length == 0) {
            break;
        }
        text.remove_suffix(length);
    }
    return text;
}

// `text` with its Latin and Russian letters in lower case.
std::string lower_case(std::string_view text) {
    std::string out;
    for (std::size_t pos = 0; pos < text.size();) {
        const auto [code_point, length, valid] = detail::decode(text, pos);
        if (valid && detail::is_upper(code_point)) {
            detail::encode(detail::swap_case(code_point), out);
        } else {
            out += text.substr(pos, length);
        }
        pos += length;
    }
    return out;
}

// The currency of the mark `text`; nullptr when it is not a mark for this side of the number.
const Currency* currency_of(std::string_view text, bool before) noexcept {
    const auto* mark = std::find_if(kMarks.begin(), kMarks.end(), [&](const Mark& m) {
        return m.text == text && (m.before || !before);
    });
    return mark != kMarks.end() ? mark->currency : nullptr;
}

// Reads a whole number, whose groups of three digits may be separated by spaces or, with `commas`, by
// commas.
std::optional<std::uint64_t> read_whole(std::string_view text, bool commas) {
    std::string digits;
    std::size_t group = 0;  // digits since the last separator
    bool with_space = false;
    bool with_comma = false;
    while (!text.empty()) {
        if (is_digit(text.front())) {
            digits += text.front();
            ++group;
            text.remove_prefix(1);
            continue;
        }
        const bool comma = commas && text.front() == ',';
        const auto length = comma ? 1 : leading_space(text);
        const bool first = !with_space && !with_comma;
        if (length == 0 || (first ? group == 0 || group > 3 : group != 3)) {
            return std::nullopt;
        }
        (comma ? with_comma : with_space) = true;
        group = 0;
        text.remove_prefix(length);
    }
    const bool grouped = with_space || with_comma;
    if ((grouped && group != 3) || (with_space && with_comma) || digits.empty() || digits.size() > kMaxDigits ||
        (digits.size() > 1 && digits.front() == '0')) {
        return std::nullopt;
    }
    std::uint64_t whole = 0;
    for (const char digit : digits) {
        whole = whole * 10 + static_cast<std::uint64_t>(digit - '0');
    }
    return whole;
}

// Reads a trimmed lower-case text; std::nullopt when it is not exactly one number or amount.
std::optional<Amount> read_amount(std::string_view text, std::string_view separator) {
    constexpr std::string_view digits = "0123456789";
    const auto begin = text.find_first_of(digits);
    if (begin == std::string_view::npos) {
        return std::nullopt;
    }
    const auto end = text.find_last_of(digits) + 1;
    auto before = text.substr(0, begin);
    auto after = text.substr(end);
    auto number = text.substr(begin, end - begin);

    Amount amount;
    before.remove_suffix(trailing_space(before));
    after.remove_prefix(leading_space(after));
    if (!before.empty() || !after.empty()) {
        amount.currency = before.empty() ? currency_of(after, false) : currency_of(before, true);
        if (amount.currency == nullptr || (!before.empty() && !after.empty())) {
            return std::nullopt;
        }
    }

    if (number.size() > 2 && is_digit(number[number.size() - 2])) {
        const auto rest = number.substr(0, number.size() - 2);
        for (const auto mark : {separator, std::string_view("-")}) {
            if (rest.ends_with(mark)) {
                amount.cents = number.substr(rest.size());
                number = rest.substr(0, rest.size() - mark.size());
                break;
            }
        }
    }
    const auto whole = read_whole(number, separator == ".");
    if (!whole) {
        return std::nullopt;
    }
    amount.whole = *whole;
    return amount;
}

// The form of a noun of the language after the number `n`.
std::string_view noun_form(const Noun& russian, const Noun& english, std::uint64_t n, Layout language) noexcept {
    if (language == Layout::Ru) {
        return russian_form(russian, n);
    }
    return n == 1 ? english.one : english.many;
}

// Upper-cases the first letter of the lower-case `text`.
std::string capitalised(const std::string& text) {
    const auto first = detail::decode(text, 0);
    std::string out;
    detail::encode(detail::swap_case(first.code_point), out);
    return out + text.substr(first.length);
}

}  // namespace

std::optional<std::string> number_to_words(std::string_view utf8, Layout language,
                                           std::string_view decimal_separator) {
    const auto text = trimmed(utf8);
    const auto lower = lower_case(text);
    const auto amount = read_amount(lower, decimal_separator.empty() ? "." : decimal_separator);
    if (!amount) {
        return std::nullopt;
    }
    auto words = capitalised(whole_number(amount->whole, language));
    const auto* currency = amount->currency;
    if (currency == nullptr && !amount->cents.empty()) {
        currency = language == Layout::Ru ? &kRub : &kUsd;
    }
    if (currency != nullptr) {
        append_word(words, noun_form(currency->russian, currency->english, amount->whole, language));
    }
    if (!amount->cents.empty()) {
        const auto cents = static_cast<std::uint64_t>((amount->cents[0] - '0') * 10 + (amount->cents[1] - '0'));
        append_word(words, amount->cents);
        append_word(words, noun_form(currency->russian_small, currency->english_small, cents, language));
    }
    const auto begin = static_cast<std::size_t>(text.data() - utf8.data());
    return std::string(utf8.substr(0, begin)) + words + std::string(utf8.substr(begin + text.size()));
}

}  // namespace punto
