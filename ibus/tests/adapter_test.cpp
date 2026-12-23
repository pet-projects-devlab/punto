#include "fakes.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace punto::ibus;
using namespace punto::ibus::test;
using namespace std::chrono_literals;
using punto::Layout;
using punto::Report;
using punto::Timer;

namespace {

constexpr std::uint32_t kPause = 0xFF13;
constexpr std::uint32_t kBackSpace = 0xFF08;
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
    void report(const std::string& text) { adapter.reported(at_end(text)); }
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
    const auto state = GENERATE(key_state::kShift, key_state::kControl, key_state::kAlt, key_state::kMod4,
                                key_state::kSuper);
    f.type("ghbdtn");
    CHECK(f.tap(kPause, "", state));
    f.turn();
    CHECK(f.finish().empty());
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
    CHECK(f.finish() == Lines{"commit привет", "key x"});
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
    f.adapter.set_enabled(false);
    CHECK(f.type("ghbdtn"));
    CHECK(f.tap(kPause));
    f.turn();
    CHECK(f.finish().empty());
    f.adapter.set_enabled(true);
    f.hotkey();
    CHECK(f.finish().empty());
    f.type("ghbdtn");
    f.hotkey();
    CHECK(f.finish() == Lines{"backspace 6", "commit привет"});
}
