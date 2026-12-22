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

// Checks that no text of `texts` is written in words, in either language.
void check_unreadable(const std::vector<std::string>& texts, std::string_view separator = ".") {
    for (const auto& text : texts) {
        CAPTURE(text);
        CHECK_FALSE(number_to_words(text, Layout::Ru, separator));
        CHECK_FALSE(number_to_words(text, Layout::Us, separator));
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

TEST_CASE("Amount without a currency gets the currency of the language") {
    CHECK(words("247-23", Layout::Ru) == "Двести сорок семь рублей 23 копейки");
    CHECK(words("247-23", Layout::Us) == "Two hundred forty-seven dollars 23 cents");
}

TEST_CASE("Explicit currency wins over the language") {
    CHECK(words("$247-23", Layout::Ru) == "Двести сорок семь долларов 23 цента");
    CHECK(words("247-23 руб", Layout::Us) == "Two hundred forty-seven rubles 23 kopecks");
}

TEST_CASE("Whole amount with a currency has no kopecks") {
    CHECK(words("$247", Layout::Ru) == "Двести сорок семь долларов");
    CHECK(words("$247", Layout::Us) == "Two hundred forty-seven dollars");
    CHECK(words("247 ₽", Layout::Ru) == "Двести сорок семь рублей");
}

TEST_CASE("Russian currency names agree with the number") {
    check_words({{"1-01", "Один рубль 01 копейка"},
                 {"2-02", "Два рубля 02 копейки"},
                 {"5-05", "Пять рублей 05 копеек"},
                 {"11-11", "Одиннадцать рублей 11 копеек"},
                 {"21-21", "Двадцать один рубль 21 копейка"},
                 {"112-12", "Сто двенадцать рублей 12 копеек"},
                 {"1000-00", "Одна тысяча рублей 00 копеек"},
                 {"0-50", "Ноль рублей 50 копеек"},
                 {"$1-01", "Один доллар 01 цент"},
                 {"$3-03", "Три доллара 03 цента"},
                 {"$11-11", "Одиннадцать долларов 11 центов"}},
                Layout::Ru);
}

TEST_CASE("English currency names agree with the number") {
    check_words({{"1-01", "One dollar 01 cent"},
                 {"0-00", "Zero dollars 00 cents"},
                 {"21-21", "Twenty-one dollars 21 cents"},
                 {"₽1-01", "One ruble 01 kopeck"},
                 {"₽2-02", "Two rubles 02 kopecks"}},
                Layout::Us);
}

TEST_CASE("Every currency mark is recognised") {
    const auto check_marks = [](const std::vector<std::string>& after, const std::vector<std::string>& before,
                                const std::string& expected) {
        for (const std::string space : {"", " ", "\u00A0"}) {
            for (const auto& mark : after) {
                CAPTURE(mark, space);
                CHECK(words("5" + space + mark, Layout::Ru) == expected);
            }
            for (const auto& mark : before) {
                CAPTURE(mark, space);
                CHECK(words(mark + space + "5", Layout::Ru) == expected);
            }
        }
    };
    check_marks({"₽", "RUB", "р", "р.", "руб", "руб.", "рубль", "рубля", "рублей", "ruble", "rubles", "rouble",
                 "roubles"},
                {"₽", "RUB"}, "Пять рублей");
    check_marks({"$", "USD", "долл", "долл.", "доллар", "доллара", "долларов", "dollar", "dollars"}, {"$", "USD"},
                "Пять долларов");
    CHECK(words("247,23\u00A0₽", Layout::Ru, ",") == "Двести сорок семь рублей 23 копейки");
}

TEST_CASE("Letter case of a currency mark does not matter") {
    check_words({{"5 РУБ.", "Пять рублей"},
                 {"5 Рублей", "Пять рублей"},
                 {"usd 5", "Пять долларов"},
                 {"5 Dollars", "Пять долларов"}},
                Layout::Ru);
}

TEST_CASE("Given decimal separator is used") {
    CHECK(words("247,23", Layout::Ru, ",") == "Двести сорок семь рублей 23 копейки");
    CHECK(words("247.23", Layout::Ru, ".") == "Двести сорок семь рублей 23 копейки");
    CHECK(words("247.23", Layout::Ru, "") == "Двести сорок семь рублей 23 копейки");
}

TEST_CASE("Hyphen separates kopecks with any separator") {
    CHECK(words("247-23", Layout::Ru, ",") == "Двести сорок семь рублей 23 копейки");
    CHECK(words("247-23", Layout::Ru, ".") == "Двести сорок семь рублей 23 копейки");
}

TEST_CASE("Other decimal separator is unreadable") {
    check_unreadable({"247.23"}, ",");
    check_unreadable({"247,23"}, ".");
}

TEST_CASE("Other count of decimal digits is unreadable") {
    check_unreadable({"247-2", "247-235", "247-", "$247-5", "-23"});
}

TEST_CASE("Spaces between thousands are read") {
    for (const std::string space : {" ", "\u00A0", "\u2009", "\u202F"}) {
        CAPTURE(space);
        CHECK(words("1" + space + "247-23", Layout::Ru) == "Одна тысяча двести сорок семь рублей 23 копейки");
    }
    CHECK(words("1 000 005 руб", Layout::Ru) == "Один миллион пять рублей");
}

TEST_CASE("Commas between thousands are read when the separator is a dot") {
    check_words({{"$1,234.56", "One thousand two hundred thirty-four dollars 56 cents"},
                 {"1,000,005", "One million five"}},
                Layout::Us);
}

TEST_CASE("Commas between thousands are unreadable when the separator is a comma") {
    check_unreadable({"1,234", "1,234,567", "1,234-56"}, ",");
}

TEST_CASE("Wrong groups are unreadable") {
    check_unreadable({"12 34", "1234 567", "1  234", "1 23-45", "1,23", "1,234 567", "1 234,567"});
}

TEST_CASE("Blanks around the number are kept") {
    CHECK(words(" 247 \t", Layout::Ru) == " Двести сорок семь \t");
    CHECK(words("247-23\n", Layout::Ru) == "Двести сорок семь рублей 23 копейки\n");
}

TEST_CASE("Other text is unreadable") {
    check_unreadable({"", " ", "abc", "$", "руб", "Итого 247", "247 штук", "247 2480", "12-34-56", "$247 руб",
                      "$5$", "5  руб", "руб 5", "247 руб. 23 коп.", "247\xFF"});
    // Text cut inside a character and marks or separators next to nothing.
    check_unreadable({"247\xE2", ",23", "$ "}, ",");
}

TEST_CASE("Signs and leading zeros are unreadable") {
    check_unreadable({"-5", "+5", "007", "00", "00-50", "0 123"});
}

TEST_CASE("Number of a trillion or more is unreadable") {
    check_unreadable({"1000000000000", "1 000 000 000 000", std::string(30, '9')});
}
