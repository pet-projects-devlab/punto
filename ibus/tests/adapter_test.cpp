#include "fakes.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace punto::ibus;
using namespace punto::ibus::test;
using namespace std::chrono_literals;
using punto::Layout;
using punto::Report;
using punto::Timer;

namespace {

constexpr std::uint32_t kPause = 0xFF13;
constexpr std::uint32_t kBreak = 0xFF6B;
constexpr std::uint32_t kBackSpace = 0xFF08;
constexpr std::uint32_t kShiftL = 0xFFE1;
constexpr std::uint32_t kLeft = 0xFF51;
constexpr std::uint32_t kEnd = 0xFF57;
constexpr std::uint32_t kF12 = 0xFFC9;
const std::string kShell = "gnome-shell";
const std::string kGtk = "gtk3-im:app";

// An adapter whose events come from one engine at a time.
struct Fixture {
    FakeHost host;
    Adapter adapter{host};
    Layout engine = Layout::Us;

    void focus(const std::string& client = kShell, const std::string& context = "/context/1") {
        adapter.focus_in(engine, {client, context});
    }
    // Presses and releases a key; true when both events passed.
    bool tap(std::uint32_t keyval, const std::string& text = {}, std::uint32_t state = 0) {
        const bool pressed = adapter.key(engine, press(keyval, text, state));
        const bool released = adapter.key(engine, release(keyval, text, state));
        return !pressed && !released;
    }
    // True when all keys passed.
    bool type(std::string_view ascii) {
        return std::ranges::all_of(
            ascii, [&](char c) { return tap(static_cast<unsigned char>(c), std::string(1, c)); });
    }
    // The next turn of the main loop.
    void turn() {
        if (host.timers.erase(Timer::Commit) != 0) {
            adapter.timer_expired(Timer::Commit);
        }
    }
    // True when the press and the release of the hotkey are consumed.
    bool hotkey() {
        const bool pressed = adapter.key(engine, press(kPause));
        const bool released = adapter.key(engine, release(kPause));
        turn();
        return pressed && released;
    }
    // The reports and the selection hotkeys come at a later time than everything before.
    void report(const std::string& text) {
        host.time += 1ms;
        adapter.reported(at_end(text));
    }
    // The field reports that all of its text is selected.
    void select(const std::string& text) {
        auto report = at_end(text);
        report.anchor = 0;
        host.time += 1ms;
        adapter.reported(report);
    }
    // Presses and releases a selection hotkey, then its modifier; true when the hotkey is consumed.
    bool action(std::uint32_t state = key_state::kShift, std::uint32_t keyval = kPause) {
        host.time += 1ms;
        const bool pressed = adapter.key(engine, press(keyval, "", state));
        const bool released = adapter.key(engine, release(keyval, "", state));
        if (state == key_state::kShift) {
            CHECK_FALSE(adapter.key(engine, release(kShiftL, "", state)));
        }
        return pressed && released;
    }
    // The extension answers the latest request with a selection that changed `age` ago.
    void answer(const std::string& text, std::chrono::milliseconds age = 0ms, bool too_long = false) {
        adapter.primary_read(host.request, host.time - age, too_long, text);
    }
    // What the Shell does for a switch: the Russian engine takes over the context.
    void finish_switch(const std::string& client = kShell) {
        adapter.reset();
        adapter.focus_out();
        focus("fake", "/context/fake");
        adapter.focus_out();
        engine = Layout::Ru;
        focus(client);
    }
    // The undo waits for this after the modifiers are released.
    void undo_time() {
        if (host.timers.erase(Timer::Undo) != 0) {
            adapter.timer_expired(Timer::Undo);
        }
        turn();
    }
    // The wait of the queue ends.
    void expire() {
        if (host.wait) {
            host.time += *host.wait;
            host.wait.reset();
            adapter.wait_expired();
        }
    }
    // All output until nothing waits any more.
    Lines finish() {
        while (host.wait) {
            expire();
        }
        return host.take();
    }
};

}  // namespace

TEST_CASE("Hotkey converts the typed word") {
    Fixture f;
    f.focus();
    CHECK(f.type("ghbdtn"));
    CHECK(f.host.take().empty());
    SECTION("Pause alone") { CHECK(f.hotkey()); }
    SECTION("with Caps Lock and Num Lock on") {
        CHECK(f.adapter.key(f.engine, press(kPause, "", 1U << 1 | 1U << 4)));
        f.turn();
        // The release belongs to the consumed press, whatever is held by then.
        CHECK(f.adapter.key(f.engine, release(kPause, "", key_state::kShift)));
    }
    CHECK(f.host.take() == Lines{"backspace 6"});
    CHECK(f.host.wait == 30ms);
    CHECK(f.finish() == Lines{"commit привет"});
    CHECK_FALSE(f.adapter.key(f.engine, release(kPause)));
}

TEST_CASE("Pause with a modifier passes") {
    Fixture f;
    f.focus();
    const auto state = GENERATE(key_state::kMod4, key_state::kSuper, key_state::kControl | key_state::kAlt);
    f.type("ghbdtn");
    CHECK(f.tap(kPause, "", state));
    f.turn();
    CHECK(f.finish().empty());
    // Not the hotkeys with one of these modifiers less.
    CHECK_FALSE(f.tap(kPause, "", key_state::kControl));
    CHECK_FALSE(f.tap(kPause, "", key_state::kAlt));
}

TEST_CASE("Second hotkey during the wait restores the word") {
    Fixture f;
    f.focus();
    f.type("ghbdtn");
    f.report("ghbdtn");
    f.hotkey();
    f.hotkey();
    CHECK(f.host.take() == Lines{"backspace 6"});
    f.host.time += 100ms;
    f.report("");
    CHECK(f.host.take() == Lines{"commit привет", "backspace 6"});
    f.host.time += 100ms;
    f.report("");
    CHECK(f.host.take() == Lines{"commit ghbdtn"});
}

TEST_CASE("Keys typed right after the hotkey follow its text") {
    Fixture f;
    f.focus();
    f.type("ghbdtn");
    // The press comes before the next turn of the main loop.
    CHECK(f.adapter.key(f.engine, press(kPause)));
    CHECK(f.adapter.key(f.engine, press('x', "x")));
    CHECK(f.host.take() == Lines{"backspace 6"});
    CHECK(f.finish() == Lines{"commit приветx"});
}

TEST_CASE("Held keys keep their presses and releases together") {
    Fixture f;
    f.focus();
    f.type("ghbdtn");
    f.report("ghbdtn");
    f.hotkey();
    f.host.take();
    SECTION("the release of a shortcut passes, also when its key was held back before") {
        CHECK_FALSE(f.tap('v', "v"));
        CHECK_FALSE(f.adapter.key(f.engine, press('v', "v", key_state::kControl)));
        CHECK_FALSE(f.adapter.key(f.engine, release('v', "v", key_state::kControl)));
        CHECK(f.finish() == Lines{"commit приветv"});
    }
    SECTION("a letter still held down repeats as text") {
        // The application never saw its press, so it does not get the repeated ones either.
        CHECK(f.adapter.key(f.engine, press('x', "x")));
        CHECK(f.finish() == Lines{"commit приветx"});
        CHECK(f.adapter.key(f.engine, press('x', "x")));
        CHECK(f.adapter.key(f.engine, press('x', "x")));
        CHECK(f.host.take() == Lines{"commit x", "commit x"});
        CHECK(f.adapter.key(f.engine, release('x', "x")));
        CHECK(f.tap('y', "y"));
        f.hotkey();
        CHECK(f.host.take() == Lines{"backspace 10"});
    }
}

TEST_CASE("Way of erasing follows the field") {
    Fixture f;
    SECTION("Terminal gets erasing and text in one commit") {
        f.focus(GENERATE(kShell, kGtk));
        f.adapter.capabilities(true);
        f.adapter.purpose(Purpose::Terminal);
        f.report("ghbdtn");
        f.type("ghbdtn");
        f.hotkey();
        CHECK(f.host.take() == Lines{"commit \x7f\x7f\x7f\x7f\x7f\x7fпривет"});
    }
    SECTION("XWayland field is erased directly") {
        f.focus(kGtk);
        f.adapter.capabilities(true);
        f.type("ghbdtn");
        f.report("ghbdtn");
        f.hotkey();
        CHECK(f.host.take() == Lines{"delete 6", "commit привет"});
    }
    SECTION("XWayland field without text gets BackSpaces") {
        f.focus(kGtk);
        f.adapter.capabilities(true);
        f.report("");
        f.type("ghbdtn");
        f.hotkey();
        CHECK(f.host.take() == Lines{"backspace 6"});
    }
}

// The hard rule: such a request can abort GNOME Shell and end the session.
TEST_CASE("Wayland applications are never asked to delete text") {
    const auto client = GENERATE(kShell, kGtk);
    const auto purpose = GENERATE(Purpose::Other, Purpose::Terminal, Purpose::Password);
    const auto reports_text = GENERATE(true, false);
    // Reports before the hotkey: current, late, too short, empty, none.
    const auto reports = GENERATE(Lines{"ab ghbdtn"}, Lines{"ab gh"}, Lines{"gh"}, Lines{""}, Lines{});
    CAPTURE(client, static_cast<int>(purpose), reports_text, reports);

    Fixture f;
    f.focus(client);
    f.adapter.capabilities(reports_text);
    f.adapter.purpose(purpose);
    f.type("ab ghbdtn");
    for (const auto& text : reports) {
        f.report(text);
    }
    Lines output;
    const auto collect = [&](const Lines& lines) { output.insert(output.end(), lines.begin(), lines.end()); };
    f.hotkey();  // convert
    collect(f.finish());
    f.report("ab привет");
    f.hotkey();  // restore
    f.report("ab ");
    collect(f.finish());
    f.type(" b");
    f.hotkey();
    f.hotkey();  // both during one wait
    collect(f.finish());

    const bool deletes =
        std::ranges::any_of(output, [](const std::string& line) { return line.starts_with("delete"); });
    CHECK(output.empty() == (purpose == Purpose::Password));
    if (client == kShell) {
        CHECK_FALSE(deletes);
    } else {
        CHECK(deletes == (purpose == Purpose::Other && reports_text));
    }
}

TEST_CASE("Focus change forgets the word") {
    Fixture f;
    f.focus();
    f.type("ghbdtn");
    SECTION("the same context") {
        f.adapter.focus_out();
        f.focus();
    }
    SECTION("through the client fake") {
        f.adapter.reset();
        f.adapter.focus_out();
        f.focus("fake", "/context/fake");
        f.adapter.focus_out();
        f.focus();
    }
    SECTION("without a focus loss") { f.focus(); }
    SECTION("focus lost twice") {
        f.adapter.focus_out();
        f.adapter.focus_out();
        f.adapter.reset();
    }
    SECTION("while the client fake has the focus") {
        f.adapter.focus_out();
        f.focus("fake", "/context/fake");
    }
    f.hotkey();
    CHECK(f.finish().empty());
}

TEST_CASE("Events without a focused field do nothing") {
    Fixture f;
    f.adapter.focus_out();
    f.adapter.reset();
    f.report("ab ghbdtn");
    CHECK(f.type("ghbdtn"));
    CHECK(f.tap(kPause));
    f.turn();
    CHECK(f.finish().empty());
}

TEST_CASE("First focus told twice is one field") {
    Fixture f;
    f.host.attached = true;
    SECTION("after an own switch") {
        f.focus();
        f.type("ghbdtn");
        f.hotkey();
        CHECK(f.finish() == Lines{"backspace 6", "commit привет", "switch ru"});
        f.adapter.focus_out();
        f.engine = Layout::Ru;
        f.focus("", "");
        Lines output{"switch us"};  // nothing is erased or committed
        SECTION("with the same context") {
            f.focus();
            CHECK(f.adapter.client() == kShell);
            output = {"backspace 6", "commit ghbdtn", "switch us"};
        }
        SECTION("not with another context") { f.focus(kShell, "/context/2"); }
        SECTION("not after a focus loss") {
            f.adapter.focus_out();
            f.focus();
        }
        SECTION("not from another engine") {
            f.engine = Layout::Us;
            f.focus();
            output = {"switch ru"};
        }
        SECTION("not once more without a client") { f.focus("", ""); }
        f.hotkey();
        CHECK(f.finish() == output);
    }
    SECTION("in the first field") {
        f.focus("", "");
        f.type("ghbdtn");
        f.focus();
        f.hotkey();
        CHECK(f.finish() == Lines{"backspace 6", "commit привет", "switch ru"});
    }
    SECTION("the client tells how to erase") {
        f.focus("", "");
        f.adapter.capabilities(true);
        f.type("ghbdtn");
        f.report("ghbdtn");
        f.focus(kGtk);
        f.hotkey();
        CHECK(f.finish() == Lines{"delete 6", "commit привет", "switch ru"});
    }
    SECTION("not when the client was known") {
        f.focus();
        f.type("ghbdtn");
        SECTION("without the client") { f.focus("", ""); }
        SECTION("with it") { f.focus(); }
        f.hotkey();
        CHECK(f.finish() == Lines{"switch ru"});
    }
}

TEST_CASE("Click forgets the word") {
    Fixture f;
    f.focus();
    f.type("ghbdtn");
    f.adapter.reset();
    f.hotkey();
    CHECK(f.finish().empty());
}

TEST_CASE("Reset after BackSpace keeps the word in XWayland") {
    Fixture f;
    f.focus(kGtk);
    f.type("ghbdtnm");
    CHECK(f.tap(kBackSpace));

    SECTION("2 ms later") {
        f.host.time += 2ms;
        f.adapter.reset();
        f.hotkey();
        CHECK(f.finish() == Lines{"backspace 6", "commit привет"});
        // An own output causes a reset, too.
        f.host.time += 2ms;
        f.adapter.reset();
        f.hotkey();
        CHECK(f.finish() == Lines{"backspace 6", "commit ghbdtn"});
    }
    SECTION("60 ms later") {
        f.host.time += 60ms;
        f.adapter.reset();
        f.hotkey();
        CHECK(f.finish().empty());
    }
}

TEST_CASE("Reset after BackSpace forgets the word in Wayland") {
    Fixture f;
    f.focus();
    f.type("ghbdtnm");
    f.tap(kBackSpace);
    f.adapter.reset();
    f.hotkey();
    CHECK(f.finish().empty());
}

TEST_CASE("Nothing is done in password fields") {
    Fixture f;
    f.focus();
    SECTION("from the start") { f.adapter.purpose(Purpose::Password); }
    SECTION("after a word was typed") {
        f.type("ghbdtn");
        f.adapter.purpose(Purpose::Password);
    }
    CHECK(f.type("ghbdtn"));
    CHECK(f.tap(kPause));
    f.adapter.purpose(Purpose::Other);
    f.hotkey();
    CHECK(f.finish().empty());
}

TEST_CASE("Waiting and kept text stay out of password fields") {
    Fixture f;
    f.focus();
    f.type("ab ghbdtn");
    f.report("ab ghbdtn");
    SECTION("before the erasing") { CHECK(f.adapter.key(f.engine, press(kPause))); }
    SECTION("during the wait") { f.hotkey(); }
    f.host.take();
    f.adapter.purpose(Purpose::Password);
    f.turn();
    f.report("ab ");
    CHECK(f.finish().empty());
    f.adapter.focus_out();
    f.focus();
    f.adapter.purpose(Purpose::Password);
    f.report("ab ");
    CHECK(f.finish().empty());
}

TEST_CASE("Kept text goes only to its field and switches nothing") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.type("ab ghbdtn");
    f.report("ab ghbdtn");
    f.hotkey();
    CHECK(f.host.take() == Lines{"backspace 6"});
    f.adapter.focus_out();
    f.focus();
    f.report("xyz");
    f.adapter.focus_out();
    f.focus();
    CHECK(f.host.take().empty());
    SECTION("before a key press") {
        f.report("ab ");
        CHECK(f.host.take() == Lines{"commit привет"});
    }
    SECTION("not after a hotkey") {
        CHECK(f.adapter.key(f.engine, press(kPause)));
        f.report("ab ");
        CHECK(std::ranges::count(f.host.take(), "commit привет") == 0);
    }
}

TEST_CASE("Disabled adapter passes every key") {
    Fixture f;
    f.focus();
    f.type("ghbdtn");
    f.adapter.configure({}, {.enabled = false, .excluded_programs = {}});
    CHECK(f.type("ghbdtn"));
    CHECK(f.tap(kPause));
    f.turn();
    CHECK(f.finish().empty());
    f.adapter.configure({}, {});
    f.hotkey();
    CHECK(f.finish().empty());
    f.type("ghbdtn");
    f.hotkey();
    CHECK(f.finish() == Lines{"backspace 6", "commit привет"});
}

namespace {

// A field with a converted word whose switch to the Russian engine has been requested.
struct Switched : Fixture {
    explicit Switched(const std::string& client = kShell) {
        host.attached = true;
        focus(client);
        type("ghbdtn");
        hotkey();
        first = finish();
    }
    Lines first;
};

}  // namespace

TEST_CASE("Layout switch follows the text") {
    Switched f;
    CHECK(f.first == Lines{"backspace 6", "commit привет", "switch ru"});
    CHECK(f.host.switch_limit);
    f.finish_switch();
    CHECK_FALSE(f.host.switch_limit);
    CHECK(f.host.take().empty());

    SECTION("and the keys held back") {
        f.type("j");
        f.hotkey();
        CHECK(f.host.take() == Lines{"backspace 7"});
        CHECK(f.adapter.key(f.engine, press('x', "x")));
        CHECK(f.finish() == Lines{"commit ghbdtnjx", "switch us"});
    }
}

TEST_CASE("Word survives the own switch") {
    const auto client = GENERATE(kShell, kGtk);
    Switched f(client);
    f.finish_switch(client);
    f.hotkey();
    CHECK(f.finish() == Lines{"backspace 6", "commit ghbdtn", "switch us"});
}

TEST_CASE("Hotkey during the own switch waits for it") {
    Switched f;
    SECTION("once") {
        f.hotkey();
        f.expire();
        CHECK(f.host.take().empty());
        f.finish_switch();
        CHECK(f.finish() == Lines{"backspace 6", "commit ghbdtn", "switch us"});
    }
    SECTION("twice, so that the active engine is the right one at the end") {
        f.hotkey();
        f.hotkey();
        f.finish_switch();
        CHECK(f.finish() == Lines{"backspace 6", "commit ghbdtn", "backspace 6", "commit привет"});
        CHECK_FALSE(f.host.switch_limit);
    }
}

TEST_CASE("Way of erasing survives the own switch") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.adapter.purpose(Purpose::Terminal);
    f.type("ghbdtn");
    f.hotkey();
    f.finish();
    f.hotkey();
    f.adapter.focus_out();
    f.engine = Layout::Ru;
    f.focus();
    CHECK(f.finish() == Lines{"commit \x7f\x7f\x7f\x7f\x7f\x7fghbdtn", "switch us"});
}

TEST_CASE("Switch that does not happen releases the events") {
    Switched f;
    SECTION("the field lost the focus") {
        f.adapter.reset();
        f.adapter.focus_out();
        SECTION("500 ms pass") { f.adapter.switch_expired(); }
        SECTION("500 ms pass with a hotkey waiting") {
            f.hotkey();
            f.adapter.switch_expired();
        }
        SECTION("another field gets the focus") { f.focus(kShell, "/context/2"); }
        SECTION("another field gets the focus with a hotkey waiting") {
            f.hotkey();
            f.focus(kShell, "/context/2");
        }
        SECTION("the same engine gets the focus again") { f.focus(); }
        f.host.attached = false;
        f.hotkey();
        CHECK(f.finish().empty());
    }
    SECTION("another field gets the focus without a focus loss") {
        f.hotkey();
        f.focus(kShell, "/context/2");
        CHECK(f.finish().empty());
    }
    SECTION("the field keeps the focus and the active layout counts again") {
        f.hotkey();
        CHECK(f.host.take().empty());
        f.adapter.switch_expired();
        CHECK(f.finish() == Lines{"backspace 6", "commit ghbdtn"});
        f.hotkey();
        CHECK(f.finish() == Lines{"backspace 6", "commit привет", "switch ru"});
    }
}

TEST_CASE("Switch not requested yet is dropped at a focus loss") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.type("ab ghbdtn");
    f.report("ab ghbdtn");
    f.hotkey();
    f.adapter.focus_out();
    f.focus();
    f.report("ab ");
    CHECK(f.finish() == Lines{"backspace 6", "commit привет"});
}

TEST_CASE("Hotkey again restores the word without the extension") {
    Fixture f;
    f.host.arrive = false;
    f.focus();
    f.adapter.purpose(Purpose::Terminal);
    f.type("ghbdtn");
    f.hotkey();
    CHECK(f.finish() == Lines{"commit \x7f\x7f\x7f\x7f\x7f\x7fпривет"});
    CHECK_FALSE(f.host.switch_limit);
    f.hotkey();
    CHECK(f.finish() == Lines{"commit \x7f\x7f\x7f\x7f\x7f\x7fghbdtn"});
    f.type(" ghbdtn");
    f.hotkey();
    CHECK(f.finish() == Lines{"commit \x7f\x7f\x7f\x7f\x7f\x7fпривет"});
}

TEST_CASE("Word stays unchanged without the extension") {
    Fixture f;
    f.host.arrive = false;
    f.focus(GENERATE(kShell, std::string{}));
    f.adapter.capabilities(true);
    f.type("ghbdtn");
    f.report("ghbdtn");
    CHECK(f.hotkey());
    CHECK(f.finish().empty());
    f.type(" x");
    f.report("ghbdtn x");
    f.host.arrive = f.host.attached = true;
    f.type(" ghbdtn");
    f.hotkey();
    CHECK(f.finish() == Lines{"backspace 6", "commit привет", "switch ru"});
}

TEST_CASE("Other fields work without the extension") {
    Fixture f;
    f.host.arrive = false;
    Lines output;
    SECTION("terminal") {
        f.focus(GENERATE(kShell, kGtk));
        f.adapter.purpose(Purpose::Terminal);
        output = {"commit \x7f\x7f\x7f\x7f\x7f\x7fпривет"};
    }
    SECTION("XWayland field with reports") {
        f.focus(kGtk);
        f.adapter.capabilities(true);
        f.report("a");
        output = {"delete 6", "commit привет"};
    }
    SECTION("XWayland field without reports") {
        f.focus(kGtk);
        output = {"backspace 6", "commit привет"};
    }
    f.type("ghbdtn");
    CHECK(f.hotkey());
    CHECK(f.finish() == output);
}

TEST_CASE("Only the attached caller is served") {
    Fixture f;
    f.focus();
    f.type("a");
    f.adapter.set_program("firefox");
    f.adapter.set_program("gedit");
    CHECK(f.adapter.program("1") == "gedit");
    CHECK(f.adapter.program("another field").empty());
}

TEST_CASE("Facts end with the extension") {
    Fixture f;
    f.focus();
    f.adapter.set_program("gedit");
    f.adapter.extension_gone();
    CHECK(f.adapter.program("1").empty());
}

TEST_CASE("Focus of an unknown client counts as a field") {
    Fixture f;
    f.host.attached = true;
    f.focus("", "");
    f.adapter.capabilities(true);
    f.type("ghbdtn");
    f.report("ghbdtn");
    f.hotkey();
    // It may be GNOME Shell, so nothing is ever deleted there.
    CHECK(f.host.take() == Lines{"backspace 6"});
    f.report("");
    CHECK(f.host.take() == Lines{"commit привет", "switch ru"});

    SECTION("which the own switch keeps") {
        f.adapter.focus_out();
        f.engine = Layout::Ru;
        f.focus();
        f.hotkey();
        CHECK(f.finish() == Lines{"backspace 6", "commit ghbdtn", "switch us"});
    }
    SECTION("where every reset counts") {
        f.adapter.switch_expired();
        f.adapter.reset();
        f.hotkey();
        CHECK(f.finish() == Lines{"switch ru"});
    }
}

TEST_CASE("Own switch to an engine that does not know its client keeps only the word") {
    Switched f(kGtk);
    f.adapter.capabilities(true);
    f.report("привет");
    f.adapter.focus_out();
    f.engine = Layout::Ru;
    f.focus("", "");
    f.hotkey();
    // The client may have changed to GNOME Shell meanwhile.
    CHECK(f.adapter.client().empty());
    CHECK(f.finish() == Lines{"backspace 6", "commit ghbdtn", "switch us"});
}

namespace {

std::string repeated(std::size_t count, const std::string& text) {
    std::string result;
    for (std::size_t i = 0; i < count; ++i) {
        result += text;
    }
    return result;
}

}  // namespace

TEST_CASE("Selection hotkeys act on the selected text") {
    struct Case {
        std::uint32_t state, keyval;
        std::string selected;
        Lines output;
    };
    const auto each = GENERATE(
        Case{key_state::kShift, kPause, "ghbdtn", {"commit привет", "switch ru"}},
        Case{key_state::kAlt, kPause, "ghbdtn", {"key ffe3", "release ffe3", "commit GHBDTN"}},
        Case{key_state::kControl, kBreak, "привет", {"commit privet"}},
        Case{key_state::kControl | key_state::kShift, kBreak, "247", {"commit Two hundred forty-seven"}});
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.select(each.selected);
    CHECK(f.action(each.state, each.keyval));
    f.undo_time();
    CHECK(f.finish() == each.output);
}

TEST_CASE("Long replacement is one commit") {
    Lines undone(20, "backspace 50");
    undone.push_back("commit " + repeated(1000, "а"));
    Fixture f;
    f.focus();
    f.select(std::string(1900, 'f'));
    f.action();
    CHECK(f.finish() == Lines{"commit " + repeated(1900, "а")});

    SECTION("and so is the text of its undo") {
        f.select(repeated(1000, "а"));
        f.action();
        CHECK(f.finish() == Lines{"commit " + std::string(1000, 'f')});
        f.report(std::string(1000, 'f'));
        f.action();
        f.undo_time();
        CHECK(f.finish() == undone);
    }
    SECTION("also when the next hotkey sends the text of the undo") {
        f.select(repeated(1000, "а"));
        f.action();
        f.report(std::string(1000, 'f'));
        f.action();
        f.host.take();
        // The erasing is requested, its text comes at the next turn of the main loop.
        f.host.timers.erase(Timer::Undo);
        f.adapter.timer_expired(Timer::Undo);
        CHECK(f.adapter.key(f.engine, press(kPause)));
        CHECK(f.finish() == undone);
    }
}

TEST_CASE("Held selection hotkey acts once") {
    Fixture f;
    f.focus();
    f.select("ghbdtn");
    CHECK(f.adapter.key(f.engine, press(kPause, "", key_state::kShift)));
    CHECK(f.host.take() == Lines{"commit привет"});
    // Selected again, so that a second action would show.
    f.report("привет");
    f.select("ghbdtn");
    f.host.time += 600ms;
    CHECK(f.adapter.key(f.engine, press(kPause, "", key_state::kShift)));
    CHECK_FALSE(f.adapter.key(f.engine, release(kShiftL, "", key_state::kShift)));
    f.host.time += 600ms;
    CHECK(f.adapter.key(f.engine, press(kPause)));
    f.undo_time();
    CHECK(f.host.take().empty());
    SECTION("until its release") {
        CHECK(f.adapter.key(f.engine, release(kPause)));
        CHECK_FALSE(f.adapter.key(f.engine, release(kPause)));
        CHECK(f.adapter.key(f.engine, press(kPause, "", key_state::kShift)));
    }
    SECTION("until Shift is pressed, when the release got lost") {
        CHECK_FALSE(f.adapter.key(f.engine, press(kShiftL)));
        CHECK(f.adapter.key(f.engine, press(kPause, "", key_state::kShift)));
    }
    SECTION("until no press came for a second") {
        f.host.time += 1001ms;
        CHECK(f.adapter.key(f.engine, press(kPause, "", key_state::kShift)));
    }
    CHECK(f.host.take() == Lines{"commit привет"});
}

TEST_CASE("Alt hotkey does not open a menu") {
    Fixture f;
    f.focus();
    Lines output{"key ffe3", "release ffe3"};
    SECTION("with a selection") {
        f.select("ghbdtn");
        output.emplace_back("commit GHBDTN");
    }
    SECTION("with nothing selected") { f.report("ghbdtn"); }
    SECTION("refused") {
        f.adapter.purpose(Purpose::Terminal);
        output.emplace_back("refuse program");
    }
    CHECK(f.action(key_state::kAlt));
    CHECK(f.host.take() == output);
}

namespace {

// A field whose selection `ghbdtn` was converted, with the Russian engine active.
struct Converted : Fixture {
    explicit Converted(const std::string& client = kShell) {
        host.attached = true;
        focus(client);
        adapter.capabilities(true);
        report("ghbdtn");
        select("ghbdtn");
        action();
        CHECK(host.take() == Lines{"commit привет", "switch ru"});
        report("привет");
        finish_switch(client);
    }
    // The hotkey again; the extension answers that nothing is selected, or what was selected before.
    void again(std::uint32_t state = key_state::kShift) {
        action(state);
        CHECK(host.take() == Lines{"read 1"});
        answer("ghbdtn", 10ms);
    }
};

}  // namespace

TEST_CASE("Same hotkey undoes the action") {
    Converted f;
    CHECK(f.adapter.key(f.engine, press(kPause, "", key_state::kShift)));
    CHECK(f.adapter.key(f.engine, release(kPause, "", key_state::kShift)));
    CHECK(f.host.take() == Lines{"read 1"});
    SECTION("answered before the release of Shift") {
        f.answer("");
        f.undo_time();
        CHECK(f.host.take().empty());
        CHECK_FALSE(f.adapter.key(f.engine, release(kShiftL, "", key_state::kShift)));
    }
    SECTION("answered after it") {
        CHECK_FALSE(f.adapter.key(f.engine, release(kShiftL, "", key_state::kShift)));
        f.undo_time();
        CHECK(f.host.take().empty());
        f.answer("");
    }
    f.undo_time();
    CHECK(f.host.take() == Lines{"backspace 6"});
    f.report("");
    CHECK(f.host.take() == Lines{"commit ghbdtn", "switch us"});
}

TEST_CASE("Undo of an action needs the extension") {
    Fixture f;
    f.host.arrive = false;
    f.focus();
    f.select("ghbdtn");
    CHECK(f.action());
    CHECK(f.finish() == Lines{"commit привет"});
    f.report("привет");
    CHECK(f.action());
    f.undo_time();
    CHECK(f.finish().empty());
}

TEST_CASE("Selection repeated after its replacement does not count") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.select("ghbdtn");
    f.action();
    f.finish_switch();
    CHECK(f.host.take() == Lines{"commit привет", "switch ru"});
    f.select("ghbdtn");  // the host repeats it to the new engine
    f.action();
    CHECK(f.host.take() == Lines{"read 1"});
    f.answer("");
    f.undo_time();
    f.report("привет");
    f.report("");
    CHECK(f.finish() == Lines{"backspace 6", "commit ghbdtn", "switch us"});
}

TEST_CASE("Undo in an XWayland field erases directly") {
    Converted f(kGtk);
    f.again();
    f.undo_time();
    CHECK(f.finish() == Lines{"delete 6", "commit ghbdtn", "switch us"});
}

TEST_CASE("Other key ends the undo") {
    Converted f;
    SECTION("pressed before the hotkey") {
        f.tap('x', "x");
        f.report("приветx");
        f.again();
    }
    SECTION("pressed while the undo waits") {
        f.again();
        f.tap('x', "x");
    }
    SECTION("another hotkey") { f.again(key_state::kControl); }
    f.undo_time();
    CHECK(f.finish().empty());
}

TEST_CASE("Unsafe fields are refused") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    SECTION("terminal") {
        f.adapter.purpose(Purpose::Terminal);
        f.select("ghbdtn");
    }
    SECTION("LibreOffice") {
        f.adapter.set_program(GENERATE("libreoffice-writer", "org.libreoffice.LibreOffice", "Soffice"));
        f.select("ghbdtn");
    }
    SECTION("no report") {}
    SECTION("only empty text") { f.report(""); }
    SECTION("nothing reported since the last focus") {
        f.select("ghbdtn");
        f.focus();
    }
    CHECK(f.action());
    f.undo_time();
    CHECK(f.finish() == Lines{"refuse program"});
}

TEST_CASE("Too long text is refused") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    SECTION("reported text may hold only a part of the selection") {
        f.select(std::string(4000, 'f'));
        f.action();
        CHECK(f.finish() == Lines{"refuse too-long"});
    }
    SECTION("reported text holds the whole selection") {
        f.host.time += 1ms;
        f.adapter.reported({std::string(4000, 'f'), 2, 1});
        f.action();
        CHECK(f.finish() == Lines{"commit а", "switch ru"});
    }
    SECTION("reported selection") {
        f.host.time += 1ms;
        f.adapter.reported({std::string(4000, 'f'), 3950, 10});
        f.action();
        CHECK(f.finish() == Lines{"refuse too-long"});
    }
    SECTION("answer") {
        f.report("ab");
        f.action();
        CHECK(f.host.take() == Lines{"read 1"});
        SECTION("said to be too long") { f.answer("", 0ms, true); }
        SECTION("longer than told") { f.answer(std::string(3901, 'f')); }
        SECTION("with a result that is too long") { f.answer(std::string(1951, 'f')); }
        CHECK(f.finish() == Lines{"refuse too-long"});
        CHECK_FALSE(f.host.answer_limit);
        f.action();
        f.answer("");
        f.undo_time();
        CHECK(f.finish() == Lines{"read 2"});
        // The selection was not used, so it still counts.
        f.action(key_state::kAlt);
        f.host.take();
        f.answer("gh", 2ms);
        CHECK(f.finish() == Lines{"commit GH"});
    }
    SECTION("outdated answer that is too long") {
        f.report("ab");
        f.tap('x', "x");
        f.action();
        f.answer("", 1ms, true);
        CHECK(f.finish() == Lines{"read 1"});
    }
    SECTION("result") {
        f.select(std::string(1951, 'f'));
        f.action();
        CHECK(f.finish() == Lines{"refuse too-long"});
        SECTION("the selection stays usable") {
            f.action(key_state::kAlt);
            CHECK(f.finish() == Lines{"key ffe3", "release ffe3", "commit " + std::string(1951, 'F')});
        }
        SECTION("nothing is undone") {
            f.report(std::string(1951, 'f'));
            f.action();
            f.answer("");
            f.undo_time();
            CHECK(f.finish() == Lines{"read 1"});
        }
    }
}

TEST_CASE("No message where Punto does not work") {
    Fixture f;
    f.focus();
    bool consumed = false;
    SECTION("excluded terminal") {
        f.adapter.set_program("kitty");
        f.adapter.configure({}, {.enabled = true, .excluded_programs = {"kitty"}});
        f.adapter.purpose(Purpose::Terminal);
    }
    SECTION("password field") { f.adapter.purpose(Purpose::Password); }
    SECTION("Punto is off") {
        f.adapter.configure({}, {.enabled = false, .excluded_programs = {}});
        f.adapter.purpose(Purpose::Terminal);
    }
    SECTION("nothing selected") {
        f.report("ghbdtn");
        consumed = true;
    }
    CHECK(f.action() == consumed);
    f.undo_time();
    CHECK(f.finish().empty());
}

TEST_CASE("Reported selection is not asked for") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.select("ghbdtn");
    f.action();
    CHECK(f.finish() == Lines{"commit привет", "switch ru"});
    CHECK_FALSE(f.host.answer_limit);
}

TEST_CASE("Selection is read only for a hotkey") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.type("ghbdtn");
    f.report("ghbdtn");
    for (int i = 0; i < 3; ++i) {
        f.tap(kLeft, "", key_state::kShift);
    }
    f.tap('c', "", key_state::kControl);
    f.type("ghbdtn");
    f.hotkey();
    f.finish();
    f.finish_switch();
    SECTION("password field") { f.adapter.purpose(Purpose::Password); }
    SECTION("terminal") { f.adapter.purpose(Purpose::Terminal); }
    SECTION("LibreOffice") { f.adapter.set_program("libreoffice-writer"); }
    SECTION("excluded program") {
        f.adapter.set_program("firefox");
        f.adapter.configure({}, {.enabled = true, .excluded_programs = {"firefox"}});
    }
    SECTION("Punto is off") { f.adapter.configure({}, {.enabled = false, .excluded_programs = {}}); }
    f.report("ghbdtn");
    for (const auto state : {key_state::kShift, key_state::kAlt, key_state::kControl}) {
        f.action(state);
    }
    CHECK(f.host.request == 0);
}

TEST_CASE("Late answer is ignored") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.report("ab");
    f.action();
    CHECK(f.host.answer_limit);
    f.adapter.answer_expired();
    f.action();
    CHECK(f.finish() == Lines{"read 1", "refuse no-answer", "read 2"});
    f.adapter.primary_read(1, f.host.time, false, "vbh");
    CHECK(f.finish().empty());
    f.adapter.primary_read(2, f.host.time, false, "ghbdtn");
    CHECK(f.finish() == Lines{"commit привет", "switch ru"});
    f.adapter.primary_read(2, f.host.time, false, "ghbdtn");
    CHECK(f.finish().empty());
}

TEST_CASE("Selection from before the last key or focus does not count") {
    Fixture f;
    f.host.attached = true;
    f.adapter.configure({}, {.enabled = true, .excluded_programs = {"kitty"}});
    f.focus();
    SECTION("key") {
        f.report("ab");
        f.host.time += 1ms;
        f.tap('x', "x");
    }
    SECTION("focus") {
        f.adapter.focus_out();
        f.host.time += 1ms;
        f.focus();
    }
    SECTION("focus while the program is not known yet") {
        f.adapter.set_program("kitty");
        f.focus();
        f.adapter.focus_out();
        f.host.time += 1ms;
        f.focus();
        f.adapter.set_program("gedit");
    }
    f.report("ab");
    f.action();
    f.answer("ghbdtn", 3ms);  // before the key and the last focus
    CHECK(f.finish() == Lines{"read 1"});
    f.action();
    f.answer("ghbdtn");
    CHECK(f.finish() == Lines{"read 2", "commit привет", "switch ru"});
}

TEST_CASE("Selection from before a click does not count") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.report("ab");
    f.host.time += 1s;
    const auto age = GENERATE(60ms, 40ms);
    f.adapter.reset();
    f.action();  // 1 ms later
    f.answer("ghbdtn", age + 1ms);
    CHECK(f.finish() == (age == 60ms ? Lines{"read 1"} : Lines{"read 1", "commit привет", "switch ru"}));
}

TEST_CASE("Outdated report of a selection does not count") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.select("ghbdtn");
    f.host.time += 1ms;
    f.tap(kEnd);
    f.action();
    CHECK(f.host.take() == Lines{"read 1"});
    SECTION("nothing selected") {
        f.answer("");
        CHECK(f.finish().empty());
    }
    SECTION("something else selected") {
        f.answer("vbh");
        CHECK(f.finish() == Lines{"commit мир", "switch ru"});
    }
}

TEST_CASE("Selection repeated from the previous field does not count") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.select("ghbdtn");
    f.adapter.focus_out();
    f.focus();
    f.select("ghbdtn");
    f.action();
    CHECK(f.host.take() == Lines{"read 1"});
    f.answer("");
    CHECK(f.finish().empty());
    // The field has sent another report, so the same one is its own.
    f.report("ghbdtn");
    f.select("ghbdtn");
    f.action();
    CHECK(f.finish() == Lines{"commit привет", "switch ru"});
}

TEST_CASE("Keys pressed before the answer follow the action") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.report("ab");
    f.action();
    CHECK(f.host.take() == Lines{"read 1"});
    SECTION("text") {
        CHECK_FALSE(f.tap(' ', " "));
        CHECK_FALSE(f.tap('z', "z"));
        CHECK(f.host.take().empty());
        f.answer("ghbdtn");
        CHECK(f.finish() == Lines{"commit привет z", "switch ru"});
    }
    SECTION("a hotkey among them starts the next action") {
        Hotkeys hotkeys;
        hotkeys.of[2] = {{kF12, {}}};
        f.answer("");
        f.adapter.configure(hotkeys, {});
        f.action();
        f.tap(kF12);
        f.type("x");
        f.answer("ghbdtn");
        CHECK(f.host.take() == Lines{"read 2", "commit привет", "switch ru"});
        f.type("y");
        f.finish_switch();
        CHECK(f.host.take() == Lines{"read 3"});
        f.answer("");
        CHECK(f.host.take() == Lines{"commit xy"});
    }
    SECTION("the hotkey pressed twice converts and restores") {
        CHECK(f.adapter.key(f.engine, press(kPause, "", key_state::kShift)));
        CHECK(f.adapter.key(f.engine, release(kPause, "", key_state::kShift)));
        CHECK_FALSE(f.adapter.key(f.engine, release(kShiftL, "", key_state::kShift)));
        f.answer("vbh");
        f.finish_switch();
        CHECK(f.host.take() == Lines{"commit мир", "switch ru", "read 2"});
        f.report("мир");
        f.answer("");
        f.undo_time();
        CHECK(f.finish() == Lines{"backspace 3", "commit vbh", "switch us"});
    }
    SECTION("a letter cancels an undo that waits for Shift") {
        f.answer("vbh");
        f.report("мир");
        f.finish_switch();
        f.host.take();
        CHECK(f.adapter.key(f.engine, press(kPause, "", key_state::kShift)));
        CHECK_FALSE(f.adapter.key(f.engine, release(kShiftL, "", key_state::kShift)));
        f.type("x");
        f.answer("");
        f.undo_time();
        CHECK(f.finish() == Lines{"read 2", "commit x"});
    }
}

TEST_CASE("Action waits for a running replacement") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.type("ghbdtn");
    f.report("ghbdtn");
    f.hotkey();
    CHECK(f.host.take() == Lines{"backspace 6"});
    // Neither is a shortcut that passes.
    const auto [state, result] = GENERATE(std::pair{key_state::kAlt, "commit GHBDTN"},
                                          std::pair{key_state::kControl, "commit privet"});
    CHECK(f.action(state));
    CHECK(f.host.take() == (state == key_state::kAlt ? Lines{"key ffe3", "release ffe3"} : Lines{}));
    f.report("");
    CHECK(f.host.take() == Lines{"commit привет", "switch ru"});
    f.finish_switch();
    CHECK(f.host.take() == Lines{"read 1"});
    f.host.time += 1ms;
    f.answer(state == key_state::kAlt ? "ghbdtn" : "привет");
    CHECK(f.finish() == Lines{result});
}

TEST_CASE("Events that cancel an action") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.report("ab");
    f.action();
    f.type("x");
    CHECK(f.host.take() == Lines{"read 1"});
    Lines output{"commit x"};
    SECTION("shortcut") {
        // The letter goes out before the shortcut passes.
        CHECK_FALSE(f.adapter.key(f.engine, press('c', "", key_state::kControl)));
        CHECK(f.host.take() == output);
        CHECK_FALSE(f.adapter.key(f.engine, release('c', "", key_state::kControl)));
        output.clear();
    }
    SECTION("reset") { f.adapter.reset(); }
    SECTION("settings") { f.adapter.configure({}, {}); }
    SECTION("the extension leaves") { f.adapter.extension_gone(); }
    SECTION("focus loss") {
        f.adapter.focus_out();
        output.clear();
    }
    CHECK_FALSE(f.host.answer_limit);
    f.answer("ghbdtn");
    f.undo_time();
    CHECK(f.finish() == output);
}

TEST_CASE("Missing answer is refused") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.report("ab");
    f.action();
    f.type("x");
    CHECK(f.host.answer_limit);
    f.adapter.answer_expired();
    CHECK(f.finish() == Lines{"read 1", "refuse no-answer", "commit x"});
}

TEST_CASE("Primary selection is used once") {
    Fixture f;
    f.host.attached = true;
    f.focus();
    f.report("ab");
    f.action(key_state::kControl);
    f.answer("привет");
    CHECK(f.finish() == Lines{"read 1", "commit privet"});
    f.type("x");
    f.action(key_state::kControl);
    f.answer("");
    CHECK(f.finish() == Lines{"read 2"});
}
