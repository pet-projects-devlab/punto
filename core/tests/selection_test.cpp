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
