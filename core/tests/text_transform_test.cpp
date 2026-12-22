#include <catch2/catch_test_macros.hpp>

#include <punto/text_transform.hpp>

#include <string>

using punto::invert_case;
using punto::transliterate;

TEST_CASE("Case of every letter is inverted") {
    CHECK(invert_case("Hello Мир") == "hELLO мИР");

    const std::string lower = "abcdefghijklmnopqrstuvwxyz абвгдеёжзийклмнопрстуфхцчшщъыьэюя";
    const std::string upper = "ABCDEFGHIJKLMNOPQRSTUVWXYZ АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ";
    CHECK(invert_case(lower) == upper);
    CHECK(invert_case(upper) == lower);
}

TEST_CASE("Caps Lock text is repaired") {
    CHECK(invert_case("пРИВЕТ, ёЛКА") == "Привет, Ёлка");
}

TEST_CASE("Case inversion keeps everything that is not a letter") {
    CHECK(invert_case("1-2, №3! і 😀") == "1-2, №3! і 😀");
    CHECK(invert_case("é") == "é");
    CHECK(invert_case("a\xFF" "b") == "A\xFF" "B");
    CHECK(invert_case("").empty());
}

TEST_CASE("Majority of letters chooses the direction") {
    CHECK(transliterate("привет ok") == "privet ok");
    CHECK(transliterate("privet да") == "привет да");
}

TEST_CASE("Tie transliterates to Latin") {
    CHECK(transliterate("да ok") == "da ok");
}

TEST_CASE("Transliteration keeps everything that is not a letter") {
    CHECK(transliterate("дом №5, 10% 😀") == "dom №5, 10% 😀");
    CHECK(transliterate("dom 5, 10%") == "дом 5, 10%");
    CHECK(transliterate("1-2, 3!") == "1-2, 3!");
    CHECK(transliterate("").empty());
    CHECK(transliterate("да\xFF") == "da\xFF");
}

TEST_CASE("Every Russian letter has its Latin form") {
    // The rows of the spec table, written out literally so a typo in the library table is caught.
    struct Row {
        const char* russian;
        const char* latin;
    };
    const Row rows[] = {
        {"а", "a"},  {"б", "b"},  {"в", "v"},  {"г", "g"},  {"д", "d"},  {"е", "e"},    {"ё", "yo"},
        {"ж", "zh"}, {"з", "z"},  {"и", "i"},  {"й", "y"},  {"к", "k"},  {"л", "l"},    {"м", "m"},
        {"н", "n"},  {"о", "o"},  {"п", "p"},  {"р", "r"},  {"с", "s"},  {"т", "t"},    {"у", "u"},
        {"ф", "f"},  {"х", "kh"}, {"ц", "ts"}, {"ч", "ch"}, {"ш", "sh"}, {"щ", "shch"}, {"ъ", ""},
        {"ы", "y"},  {"ь", ""},   {"э", "e"},  {"ю", "yu"}, {"я", "ya"},
    };
    for (const auto& row : rows) {
        CAPTURE(row.russian);
        CHECK(transliterate(row.russian) == row.latin);
    }
}

TEST_CASE("Hard and soft signs are dropped") {
    CHECK(transliterate("подъезд") == "podezd");
    CHECK(transliterate("день") == "den");
    CHECK(transliterate("ОБЪЕКТ") == "OBEKT");
}

TEST_CASE("Longest Latin combination wins") {
    CHECK(transliterate("shch zh kh ts ch sh yo yu ya") == "щ ж х ц ч ш ё ю я");
    CHECK(transliterate("shchuka") == "щука");
}

TEST_CASE("Every single Latin letter has a Russian form") {
    CHECK(transliterate("a b c d e f g h i j k l m n o p q r s t u v w x z") ==
          "а б к д е ф г х и дж к л м н о п к р с т у в в кс з");
}

TEST_CASE("Latin y depends on the letter before it") {
    CHECK(transliterate("novyy") == "новый");
    CHECK(transliterate("moy") == "мой");
    CHECK(transliterate("Yeltsin") == "Йелцин");
    CHECK(transliterate("syr") == "сыр");
}

TEST_CASE("Capitalised words stay capitalised") {
    CHECK(transliterate("Щука и Юля") == "Shchuka i Yulya");
    CHECK(transliterate("Я") == "Ya");
    CHECK(transliterate("Shchuka") == "Щука");
    CHECK(transliterate("Jazz") == "Джазз");
}

TEST_CASE("All-caps words stay all-caps") {
    CHECK(transliterate("ЩУКА Жук") == "SHCHUKA Zhuk");
    CHECK(transliterate("SHCHUKA") == "ЩУКА");
    CHECK(transliterate("TAXI") == "ТАКСИ");
}
