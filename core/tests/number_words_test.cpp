#include <catch2/catch_test_macros.hpp>

#include <punto/number_words.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using punto::Layout;
using punto::number_to_words;

namespace {

using Cases = std::vector<std::pair<std::string, std::string>>;

// The number in words; a text no number is written as when it is unreadable.
std::string words(std::string_view text, Layout language, std::string_view separator = ".") {
    return number_to_words(text, language, separator).value_or("(unreadable)");
}

void check_words(const Cases& cases, Layout language, std::string_view separator = ".") {
    for (const auto& [text, expected] : cases) {
        CAPTURE(text);
        CHECK(words(text, language, separator) == expected);
    }
}

}  // namespace

TEST_CASE("Russian numerals are right") {
    const std::vector<std::string> upToTwenty{
        "Ноль",       "Один",       "Два",          "Три",          "Четыре",     "Пять",         "Шесть",
        "Семь",       "Восемь",     "Девять",       "Десять",       "Одиннадцать", "Двенадцать",  "Тринадцать",
        "Четырнадцать", "Пятнадцать", "Шестнадцать", "Семнадцать", "Восемнадцать", "Девятнадцать", "Двадцать"};
    for (std::size_t i = 0; i < upToTwenty.size(); ++i) {
        CHECK(words(std::to_string(i), Layout::Ru) == upToTwenty[i]);
    }
    check_words({{"30", "Тридцать"},     {"40", "Сорок"},      {"50", "Пятьдесят"}, {"60", "Шестьдесят"},
                 {"70", "Семьдесят"},    {"80", "Восемьдесят"}, {"90", "Девяносто"}, {"100", "Сто"},
                 {"200", "Двести"},      {"300", "Триста"},    {"400", "Четыреста"}, {"500", "Пятьсот"},
                 {"600", "Шестьсот"},    {"700", "Семьсот"},   {"800", "Восемьсот"}, {"900", "Девятьсот"}},
                Layout::Ru);
}

TEST_CASE("Russian thousands and millions agree with the numeral") {
    check_words({{"1000", "Одна тысяча"},
                 {"2000", "Две тысячи"},
                 {"5000", "Пять тысяч"},
                 {"11000", "Одиннадцать тысяч"},
                 {"21000", "Двадцать одна тысяча"},
                 {"112000", "Сто двенадцать тысяч"},
                 {"1000000", "Один миллион"},
                 {"3000000", "Три миллиона"},
                 {"12000000", "Двенадцать миллионов"},
                 {"1000000000", "Один миллиард"},
                 {"2000000000", "Два миллиарда"},
                 {"5000000000", "Пять миллиардов"}},
                Layout::Ru);
}

TEST_CASE("Russian number with several groups") {
    check_words({{"247", "Двести сорок семь"},
                 {"1000005", "Один миллион пять"},
                 {"999999999999",
                  "Девятьсот девяносто девять миллиардов девятьсот девяносто девять миллионов "
                  "девятьсот девяносто девять тысяч девятьсот девяносто девять"}},
                Layout::Ru);
}

TEST_CASE("English numerals are right") {
    const std::vector<std::string> upToTwenty{
        "Zero",   "One",    "Two",      "Three",    "Four",     "Five",    "Six",
        "Seven",  "Eight",  "Nine",     "Ten",      "Eleven",   "Twelve",  "Thirteen",
        "Fourteen", "Fifteen", "Sixteen", "Seventeen", "Eighteen", "Nineteen", "Twenty"};
    for (std::size_t i = 0; i < upToTwenty.size(); ++i) {
        CHECK(words(std::to_string(i), Layout::Us) == upToTwenty[i]);
    }
    check_words({{"30", "Thirty"},
                 {"40", "Forty"},
                 {"50", "Fifty"},
                 {"60", "Sixty"},
                 {"70", "Seventy"},
                 {"80", "Eighty"},
                 {"90", "Ninety"},
                 {"100", "One hundred"}},
                Layout::Us);
}

TEST_CASE("English number with several groups") {
    check_words({{"247", "Two hundred forty-seven"},
                 {"101", "One hundred one"},
                 {"2000", "Two thousand"},
                 {"1000005", "One million five"},
                 {"999999999999",
                  "Nine hundred ninety-nine billion nine hundred ninety-nine million "
                  "nine hundred ninety-nine thousand nine hundred ninety-nine"}},
                Layout::Us);
}
