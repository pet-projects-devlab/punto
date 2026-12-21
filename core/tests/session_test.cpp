#include <catch2/catch_test_macros.hpp>

#include <punto/session.hpp>

#include <string>
#include <string_view>

using punto::KeyInput;
using punto::Layout;
using punto::Session;

namespace {

// Presses the keys of `ascii`, each with its own character as keysym and text (Latin keysyms equal
// their ASCII codes).
void press_text(Session& session, std::string_view ascii) {
    for (const char c : ascii) {
        session.key(KeyInput{static_cast<unsigned char>(c), false, false, false, std::string(1, c)});
    }
}

}  // namespace

TEST_CASE("Text keys are typed") {
    Session session;
    press_text(session, "ghbdtn");
    const auto command = session.convert(Layout::Us);
    CHECK(command.erase == 6);
    CHECK(command.insert == "привет");
    CHECK(command.switch_to == Layout::Ru);
}

TEST_CASE("Modifier keys alone keep the word") {
    Session session;
    press_text(session, "ghbdtn");
    session.key(KeyInput{0xFFE1, false, false, false, ""});  // Shift_L
    session.key(KeyInput{0xFFE5, false, false, false, ""});  // Caps_Lock
    const auto command = session.convert(Layout::Us);
    CHECK(command.erase == 6);
    CHECK(command.insert == "привет");
    CHECK(command.switch_to == Layout::Ru);
}

TEST_CASE("Backspace key erases a typed character") {
    Session session;
    press_text(session, "ghbdtnn");
    session.key(KeyInput{0xFF08, false, false, false, ""});  // BackSpace
    const auto command = session.convert(Layout::Us);
    CHECK(command.erase == 6);
    CHECK(command.insert == "привет");
    CHECK(command.switch_to == Layout::Ru);
}

TEST_CASE("Navigation key starts over") {
    Session session;
    press_text(session, "gh");
    session.key(KeyInput{0xFF51, false, false, false, ""});  // Left
    press_text(session, "rfr");
    const auto command = session.convert(Layout::Us);
    CHECK(command.erase == 3);
    CHECK(command.insert == "как");
    CHECK(command.switch_to == Layout::Ru);
}

TEST_CASE("Shortcut key starts over") {
    Session session;
    press_text(session, "gh");
    session.key(KeyInput{0x0061, true, false, false, "a"});  // a with Ctrl
    press_text(session, "rfr");
    const auto command = session.convert(Layout::Us);
    CHECK(command.erase == 3);
    CHECK(command.insert == "как");
    CHECK(command.switch_to == Layout::Ru);
}

TEST_CASE("Enter key starts over") {
    Session session;
    press_text(session, "gh");
    session.key(KeyInput{0xFF0D, false, false, false, "\r"});  // Return
    press_text(session, "rfr");
    const auto command = session.convert(Layout::Us);
    CHECK(command.erase == 3);
    CHECK(command.insert == "как");
    CHECK(command.switch_to == Layout::Ru);
}
