#include <catch2/catch_test_macros.hpp>

#include <punto/selection.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

using punto::FieldState;
using punto::KeyInput;
using punto::Layout;
using punto::outdates_primary;
using punto::Selection;
using punto::SelectionAction;

namespace {

// A field that reports the ASCII text `before` + `selected` + `after` with `selected` selected.
FieldState selected_in(const std::string& before, const std::string& selected, const std::string& after) {
    FieldState field;
    field.text = before + selected + after;
    field.anchor = before.size();
    field.cursor = before.size() + selected.size();
    return field;
}

// A field that reports text without a selection.
FieldState with_primary(const std::string& primary) {
    FieldState field;
    field.text = "some text";
    field.primary = primary;
    return field;
}

// The text inserted by a conversion from the US layout; empty when nothing is returned.
std::string converted(Selection& selection, const FieldState& field) {
    const auto command = selection.request(SelectionAction::Convert, field, Layout::Us);
    return command ? command->insert : std::string{};
}

}  // namespace

TEST_CASE("Reported selection wins") {
    Selection selection;
    selection.report(true, true);
    auto field = selected_in("", "ghbdtn", "");
    field.primary = "other";
    CHECK(converted(selection, field) == "привет");

    // Positions count characters, not bytes, and the cursor may be on either side of the anchor.
    field.text = "мир ghbdtn мир";
    field.cursor = 4;
    field.anchor = 10;
    CHECK(converted(selection, field) == "привет");
}

TEST_CASE("Primary selection is used") {
    Selection selection;
    selection.report(true, false);
    CHECK(converted(selection, with_primary("ghbdtn")) == "привет");
}

TEST_CASE("Field that reports no text uses the primary selection") {
    Selection selection;
    FieldState field;
    field.primary = "ghbdtn";
    CHECK(converted(selection, field) == "привет");
}

TEST_CASE("Field with only empty text ignores the primary selection") {
    Selection selection;
    selection.report(false, false);
    FieldState field;
    field.primary = "ghbdtn";
    CHECK_FALSE(selection.request(SelectionAction::Convert, field, Layout::Us));

    // An empty report counts only as long as no text was reported.
    selection.report(true, false);
    selection.report(false, false);
    CHECK(converted(selection, field) == "привет");
}

TEST_CASE("Field that reports selections ignores a one-line primary selection") {
    Selection selection;
    selection.report(true, true);
    selection.report(true, false);
    CHECK_FALSE(selection.request(SelectionAction::Convert, with_primary("ghbdtn"), Layout::Us));
}

TEST_CASE("Selection across lines comes from the primary selection") {
    Selection selection;
    selection.report(true, true);
    selection.report(true, false);
    CHECK(converted(selection, with_primary("ghbdtn\nvbh")) == "привет\nмир");
}

TEST_CASE("New focus forgets what the field reported") {
    Selection selection;
    selection.report(true, true);
    selection.focus();
    selection.report(true, false);
    CHECK(converted(selection, with_primary("ghbdtn")) == "привет");
}

TEST_CASE("Password field has no selection") {
    Selection selection;
    selection.report(true, true);
    auto field = selected_in("", "ghbdtn", "");
    field.primary = "ghbdtn";
    field.password = true;
    CHECK_FALSE(selection.request(SelectionAction::Convert, field, Layout::Us));
}

TEST_CASE("Selection that may be cut is left alone") {
    Selection selection;
    selection.report(true, true);
    const std::string half(1950, 'f');
    CHECK_FALSE(selection.request(SelectionAction::Convert, selected_in(half + "f", half, ""), Layout::Us));
    CHECK_FALSE(selection.request(SelectionAction::Convert, selected_in("", half, half + "f"), Layout::Us));
    // 3900 bytes are not cut yet.
    CHECK(selection.request(SelectionAction::Convert, selected_in(half, half, ""), Layout::Us));
    // Nor is the last replacement undone: something is selected.
    CHECK_FALSE(selection.request(SelectionAction::Convert, selected_in(half + "f", half, ""), Layout::Ru));
}

TEST_CASE("Selection inside a long text is changed") {
    Selection selection;
    selection.report(true, true);
    const auto field = selected_in(std::string(1947, 'f'), "ghbdtn", std::string(1948, 'f'));
    REQUIRE(field.text.size() == 3901);
    CHECK(converted(selection, field) == "привет");
}

TEST_CASE("Keys that outdate the primary selection") {
    CHECK(outdates_primary(KeyInput{'a', false, false, false, "a"}));
    CHECK(outdates_primary(KeyInput{0xFF51, false, false, false, ""}));  // Left
    CHECK(outdates_primary(KeyInput{0xFF08, false, false, false, ""}));  // BackSpace
    CHECK(outdates_primary(KeyInput{'a', true, false, false, "a"}));
    CHECK(outdates_primary(KeyInput{'c', true, true, false, "c"}));
    CHECK(outdates_primary(KeyInput{'c', false, false, false, "c"}));
}

TEST_CASE("Keys that keep the primary selection") {
    CHECK_FALSE(outdates_primary(KeyInput{0xFFE1, false, false, false, ""}));  // Shift_L
    CHECK_FALSE(outdates_primary(KeyInput{0xFFE5, false, false, false, ""}));  // Caps_Lock
    CHECK_FALSE(outdates_primary(KeyInput{'c', true, false, false, "c"}));
    CHECK_FALSE(outdates_primary(KeyInput{0x6D3, true, false, false, "с"}));  // Cyrillic_es
}

TEST_CASE("Selection converts by its letters") {
    Selection selection;
    const auto command =
        selection.request(SelectionAction::Convert, selected_in("", "ghbdtn", ""), Layout::Ru);
    REQUIRE(command);
    CHECK(command->insert == "привет");
    CHECK(command->erase == 0);
    CHECK(command->switch_to == Layout::Ru);
}

TEST_CASE("Selection without letters converts from the active layout") {
    Selection selection;
    const auto command = selection.request(SelectionAction::Convert, selected_in("", ",", ""), Layout::Us);
    REQUIRE(command);
    CHECK(command->insert == "б");
    CHECK(command->switch_to == Layout::Ru);
}

TEST_CASE("Selection case is inverted") {
    Selection selection;
    const auto command = selection.request(SelectionAction::InvertCase, with_primary("pRIVET Мир"), Layout::Us);
    REQUIRE(command);
    CHECK(command->insert == "Privet мИР");
    CHECK(command->erase == 0);
    CHECK_FALSE(command->switch_to);
}

TEST_CASE("Selection is transliterated") {
    Selection selection;
    const auto command = selection.request(SelectionAction::Transliterate, with_primary("привет"), Layout::Ru);
    REQUIRE(command);
    CHECK(command->insert == "privet");
    CHECK(command->erase == 0);
    CHECK_FALSE(command->switch_to);
}

TEST_CASE("Other input method allows case change only without conversion") {
    Selection selection;
    const auto field = selected_in("", "ghbdtn", "");
    CHECK_FALSE(selection.request(SelectionAction::Convert, field, std::nullopt));
    const auto command = selection.request(SelectionAction::InvertCase, field, std::nullopt);
    REQUIRE(command);
    CHECK(command->insert == "GHBDTN");
    CHECK_FALSE(command->switch_to);
}

TEST_CASE("Unchanged selection is left alone") {
    Selection selection;
    CHECK_FALSE(selection.request(SelectionAction::InvertCase, with_primary("123"), Layout::Us));
    CHECK_FALSE(selection.request(SelectionAction::Convert, with_primary("123"), Layout::Us));
    // Only the line break would differ, and it is the same line break.
    CHECK_FALSE(selection.request(SelectionAction::InvertCase, with_primary("1\r\n2"), Layout::Us));
}

TEST_CASE("Empty result is left alone") {
    Selection selection;
    CHECK_FALSE(selection.request(SelectionAction::Transliterate, with_primary("ъь"), Layout::Us));
}

TEST_CASE("Same action undoes the replacement") {
    Selection selection;
    REQUIRE(converted(selection, with_primary("ghbdtn")) == "привет");
    const auto undo = selection.request(SelectionAction::Convert, with_primary(""), Layout::Ru);
    REQUIRE(undo);
    CHECK(undo->erase == 6);
    CHECK(undo->insert == "ghbdtn");
    CHECK(undo->switch_to == Layout::Us);

    // A line break is one character, whatever it was in the selection.
    REQUIRE(converted(selection, with_primary("ghbdtn\r\nvbh")) == "привет\nмир");
    const auto lines = selection.request(SelectionAction::Convert, with_primary(""), Layout::Ru);
    REQUIRE(lines);
    CHECK(lines->erase == 10);
    CHECK(lines->insert == "ghbdtn\nvbh");
}

TEST_CASE("Undo of a transliteration restores the original") {
    Selection selection;
    const auto command = selection.request(SelectionAction::Transliterate, with_primary("объезд"), Layout::Us);
    REQUIRE(command);
    const auto undo = selection.request(SelectionAction::Transliterate, with_primary(""), Layout::Us);
    REQUIRE(undo);
    CHECK(undo->erase == command->insert.size());  // the inserted text is ASCII
    CHECK(undo->insert == "объезд");
    CHECK_FALSE(undo->switch_to);
}

TEST_CASE("New selection is changed instead of undone") {
    Selection selection;
    REQUIRE(converted(selection, with_primary("ghbdtn")) == "привет");
    const auto command = selection.request(SelectionAction::Convert, with_primary("руддщ"), Layout::Ru);
    REQUIRE(command);
    CHECK(command->insert == "hello");
    CHECK(command->erase == 0);
}

TEST_CASE("Another action does not undo") {
    Selection selection;
    REQUIRE(converted(selection, with_primary("ghbdtn")) == "привет");
    CHECK_FALSE(selection.request(SelectionAction::InvertCase, with_primary(""), Layout::Ru));
    CHECK_FALSE(selection.request(SelectionAction::Convert, with_primary(""), Layout::Ru));
}

TEST_CASE("Typing ends the undo") {
    Selection selection;
    REQUIRE(converted(selection, with_primary("ghbdtn")) == "привет");
    selection.key(KeyInput{'a', false, false, false, "a"});
    CHECK_FALSE(selection.request(SelectionAction::Convert, with_primary(""), Layout::Ru));
}

TEST_CASE("Reset or committed text ends the undo") {
    Selection selection;
    REQUIRE(converted(selection, with_primary("ghbdtn")) == "привет");
    SECTION("reset or committed text") { selection.end_undo(); }
    SECTION("another field") { selection.focus(); }
    CHECK_FALSE(selection.request(SelectionAction::Convert, with_primary(""), Layout::Ru));
}

TEST_CASE("Modifier keys keep the undo") {
    Selection selection;
    REQUIRE(converted(selection, with_primary("ghbdtn")) == "привет");
    selection.key(KeyInput{0xFFE1, false, false, false, ""});  // Shift_L
    const auto undo = selection.request(SelectionAction::Convert, with_primary(""), Layout::Ru);
    REQUIRE(undo);
    CHECK(undo->erase == 6);
    CHECK(undo->insert == "ghbdtn");
}

TEST_CASE("Undo happens once") {
    Selection selection;
    REQUIRE(converted(selection, with_primary("ghbdtn")) == "привет");
    CHECK(selection.request(SelectionAction::Convert, with_primary(""), Layout::Ru));
    CHECK_FALSE(selection.request(SelectionAction::Convert, with_primary(""), Layout::Us));
}

TEST_CASE("Long replacement is not undone") {
    Selection selection;
    REQUIRE_FALSE(converted(selection, with_primary(std::string(1001, 'f'))).empty());
    CHECK_FALSE(selection.request(SelectionAction::Convert, with_primary(""), Layout::Ru));

    REQUIRE_FALSE(converted(selection, with_primary(std::string(1000, 'f'))).empty());
    const auto undo = selection.request(SelectionAction::Convert, with_primary(""), Layout::Ru);
    REQUIRE(undo);
    CHECK(undo->erase == 1000);
}

TEST_CASE("LibreOffice is left alone") {
    for (const char* program : {"libreoffice-writer", "libreoffice-startcenter", "soffice"}) {
        CAPTURE(program);
        Selection selection;
        auto field = with_primary("ghbdtn");
        field.program = program;
        for (const auto action :
             {SelectionAction::Convert, SelectionAction::InvertCase, SelectionAction::Transliterate}) {
            CHECK_FALSE(selection.request(action, field, Layout::Us));
        }
        field.primary = "247";
        CHECK_FALSE(selection.request(SelectionAction::NumberToWords, field, Layout::Us));
    }
    Selection selection;
    auto field = with_primary("ghbdtn");
    field.program = "org.kde.kate";
    CHECK(converted(selection, field) == "привет");
}

TEST_CASE("Selected amount becomes words in the language of the layout") {
    struct Case {
        std::string selected;
        std::string separator;
        Layout layout;
        std::string expected;
    };
    for (const auto& [selected, separator, layout, expected] :
         {Case{"247-23", ".", Layout::Ru, "Двести сорок семь рублей 23 копейки"},
          Case{"247-23", ".", Layout::Us, "Two hundred forty-seven dollars 23 cents"},
          Case{"247,23", ",", Layout::Ru, "Двести сорок семь рублей 23 копейки"}}) {
        CAPTURE(selected, separator);
        Selection selection;
        const auto command =
            selection.request(SelectionAction::NumberToWords, selected_in("aa ", selected, " zz"), layout, separator);
        REQUIRE(command);
        CHECK(command->erase == 0);
        CHECK(command->insert == expected);
        CHECK_FALSE(command->switch_to);
    }
}

TEST_CASE("Number action without a language returns nothing") {
    Selection selection;
    CHECK_FALSE(selection.request(SelectionAction::NumberToWords, selected_in("", "247", ""), std::nullopt));
}

TEST_CASE("Unreadable selection returns nothing") {
    Selection selection;
    CHECK_FALSE(selection.request(SelectionAction::NumberToWords, with_primary("Итого 247"), Layout::Ru));
}

TEST_CASE("Same action again restores the number") {
    Selection selection;
    REQUIRE(selection.request(SelectionAction::NumberToWords, selected_in("", "247-23", ""), Layout::Ru));
    const auto undo = selection.request(SelectionAction::NumberToWords, with_primary(""), Layout::Ru);
    REQUIRE(undo);
    CHECK(undo->erase == 35);
    CHECK(undo->insert == "247-23");
    CHECK_FALSE(undo->switch_to);
}
