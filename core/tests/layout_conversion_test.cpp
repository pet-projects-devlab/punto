#include <catch2/catch_test_macros.hpp>

#include <punto/layout.hpp>

#include <iterator>
#include <string>
#include <utility>

using punto::convert;
using punto::Layout;

TEST_CASE("Ghbdtn becomes privet") {
    CHECK(convert("ghbdtn", Layout::Us) == "привет");
}

TEST_CASE("Shifted US keys give shifted Russian characters") {
    CHECK(convert("Ghbdtn", Layout::Us) == "Привет");
    CHECK(convert("<>{}:\"~", Layout::Us) == "БЮХЪЖЭЁ");
}

TEST_CASE("US punctuation keys give Russian letters") {
    CHECK(convert(",.;'[]`", Layout::Us) == "бюжэхъё");
}

TEST_CASE("Unmapped characters are kept") {
    CHECK(convert("ghbdtn мир 😀\t", Layout::Us) == "привет мир 😀\t");
}

TEST_CASE("Ruddshch becomes hello") {
    CHECK(convert("руддщ", Layout::Ru) == "hello");
}

TEST_CASE("Russian punctuation converts by key position") {
    CHECK(convert(".,\"№;:?/", Layout::Ru) == "/?@#$^&|");
}

TEST_CASE("Full key table converts in both directions") {
    // The rows of the spec table, written out literally so a typo in the library table is caught.
    struct Row {
        const char* us_plain;
        const char* us_shift;
        const char* ru_plain;
        const char* ru_shift;
    };
    const Row rows[] = {
        {"`", "~", "ё", "Ё"},   {"1", "!", "1", "!"},   {"2", "@", "2", "\""},
        {"3", "#", "3", "№"},   {"4", "$", "4", ";"},   {"5", "%", "5", "%"},
        {"6", "^", "6", ":"},   {"7", "&", "7", "?"},   {"8", "*", "8", "*"},
        {"9", "(", "9", "("},   {"0", ")", "0", ")"},   {"-", "_", "-", "_"},
        {"=", "+", "=", "+"},   {"q", "Q", "й", "Й"},   {"w", "W", "ц", "Ц"},
        {"e", "E", "у", "У"},   {"r", "R", "к", "К"},   {"t", "T", "е", "Е"},
        {"y", "Y", "н", "Н"},   {"u", "U", "г", "Г"},   {"i", "I", "ш", "Ш"},
        {"o", "O", "щ", "Щ"},   {"p", "P", "з", "З"},   {"[", "{", "х", "Х"},
        {"]", "}", "ъ", "Ъ"},   {"a", "A", "ф", "Ф"},   {"s", "S", "ы", "Ы"},
        {"d", "D", "в", "В"},   {"f", "F", "а", "А"},   {"g", "G", "п", "П"},
        {"h", "H", "р", "Р"},   {"j", "J", "о", "О"},   {"k", "K", "л", "Л"},
        {"l", "L", "д", "Д"},   {";", ":", "ж", "Ж"},   {"'", "\"", "э", "Э"},
        {"z", "Z", "я", "Я"},   {"x", "X", "ч", "Ч"},   {"c", "C", "с", "С"},
        {"v", "V", "м", "М"},   {"b", "B", "и", "И"},   {"n", "N", "т", "Т"},
        {"m", "M", "ь", "Ь"},   {",", "<", "б", "Б"},   {".", ">", "ю", "Ю"},
        {"/", "?", ".", ","},   {"\\", "|", "\\", "/"},
    };
    STATIC_REQUIRE(std::size(rows) == 47);
    for (const auto& row : rows) {
        const std::pair<std::string, std::string> levels[] = {
            {row.us_plain, row.ru_plain},
            {row.us_shift, row.ru_shift},
        };
        for (const auto& [us, ru] : levels) {
            CAPTURE(us, ru);
            CHECK(convert(us, Layout::Us) == ru);
            CHECK(convert(ru, Layout::Ru) == us);
            CHECK(convert(convert(us, Layout::Us), Layout::Ru) == us);
            CHECK(convert(convert(ru, Layout::Ru), Layout::Us) == ru);
        }
    }
}

TEST_CASE("Empty text stays empty") {
    CHECK(convert("", Layout::Us).empty());
    CHECK(convert("", Layout::Ru).empty());
}

TEST_CASE("Invalid byte in the middle is kept") {
    CHECK(convert(std::string{"gh\xFF" "bdtn"}, Layout::Us) == std::string{"пр\xFF" "ивет"});
    // Stray continuation byte.
    CHECK(convert(std::string{"gh\x80" "bdtn"}, Layout::Us) == std::string{"пр\x80" "ивет"});
    // Lead byte whose continuation is missing: the next valid character is not swallowed.
    CHECK(convert(std::string{"gh\xE0\xA0" "bdtn"}, Layout::Us) ==
          std::string{"пр\xE0\xA0" "ивет"});
    // Sequence above U+10FFFF.
    CHECK(convert(std::string{"gh\xF4\x90\x80\x80" "bdtn"}, Layout::Us) ==
          std::string{"пр\xF4\x90\x80\x80" "ивет"});
}

TEST_CASE("Truncated sequence at the end is kept") {
    CHECK(convert(std::string{"g\xD0"}, Layout::Us) == std::string{"п\xD0"});
}

TEST_CASE("Overlong and surrogate sequences are kept") {
    const std::string overlong_inputs[] = {
        std::string{"\xC0\xAF"},
        std::string{"\xE0\x80\xAF"},
        std::string{"\xF0\x80\x80\xAF"},
    };
    for (const auto& overlong : overlong_inputs) {
        CHECK(convert(overlong, Layout::Us) == overlong);
    }
    const std::string surrogate{"\xED\xA0\x80"};
    CHECK(convert(surrogate, Layout::Us) == surrogate);
}
