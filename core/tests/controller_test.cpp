#include <catch2/catch_test_macros.hpp>

#include <punto/controller.hpp>

#include <chrono>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using punto::Controller;
using punto::FieldId;
using punto::Hotkey;
using punto::KeyInput;
using punto::KeyPress;
using punto::Layout;
using punto::Modifiers;
using punto::Report;
using punto::Timer;
using namespace std::chrono_literals;

namespace {

using Lines = std::vector<std::string>;

const FieldId kField = "field";
const FieldId kOther = "other field";

// When the host tells the controller about the texts it asked to commit.
enum class Echo { AtOnce, Late, Never };

// A host with a controller: writes the requests into `log`, one line each, and answers with settable facts.
// A key that is passed on to the application is written as `key <text>`.
class Host : public punto::Port {
public:
    Controller controller{*this};
    Lines log;
    std::map<Timer, std::chrono::microseconds> timers;

    Echo echo = Echo::AtOnce;
    bool reset_on_switch = false;
    std::set<FieldId> vanished;
    std::string program_name = "app";
    std::optional<Report> held_report;
    std::string primary_text;
    std::optional<Layout> active_layout = Layout::Us;
    std::string separator = ".";

    void commit(const FieldId& field, const std::string& text) override {
        log.push_back("commit " + text);
        if (echo == Echo::AtOnce) {
            controller.committed(field, text);
        } else if (echo == Echo::Late) {
            late_.emplace_back(field, text);
        }
    }
    void erase(const FieldId&, std::size_t count) override {
        log.push_back("erase " + std::to_string(count));
    }
    void tap_control(const FieldId&) override { log.emplace_back("tap control"); }
    void switch_layout(const FieldId&, Layout layout) override {
        log.emplace_back(layout == Layout::Us ? "layout us" : "layout ru");
        active_layout = layout;
        if (reset_on_switch) {
            controller.reset();
        }
    }
    void start_timer(Timer timer, std::chrono::microseconds delay) override { timers[timer] = delay; }
    void stop_timer(Timer timer) override { timers.erase(timer); }
    void clear_primary() override {
        log.emplace_back("clear primary");
        primary_text.clear();
    }
    bool exists(const FieldId& field) override { return !vanished.contains(field); }
    std::string program(const FieldId&) override { return program_name; }
    bool password(const FieldId&) override { return false; }
    std::optional<Report> report(const FieldId&) override { return held_report; }
    std::string primary(const FieldId&) override { return primary_text; }
    std::optional<Layout> layout(const FieldId&) override { return active_layout; }
    std::string decimal_separator() override { return separator; }

    // Presses a key; returns whether the controller consumed it.
    bool press(const KeyPress& key, const FieldId& field = kField) {
        const bool consumed = controller.press(field, key);
        if (!consumed) {
            log.push_back("key " + key.input.text);
            controller.typed(field, key.input);
        }
        for (const auto& [late_field, text] : std::exchange(late_, {})) {
            controller.committed(late_field, text);
        }
        return consumed;
    }

    // Presses the key of one character.
    bool press_character(const std::string& text) {
        KeyPress key;
        key.input = KeyInput{static_cast<unsigned char>(text.front()), false, false, false, text};
        return press(key);
    }

    void type(std::string_view ascii) {
        for (const char c : ascii) {
            press_character(std::string(1, c));
        }
    }

    // Presses the physical key 127, assigned to `hotkey`.
    bool press_hotkey(Hotkey hotkey, Modifiers held = {}, bool repeat = false) {
        return press(KeyPress{KeyInput{0xFF13, held.ctrl, held.alt, held.super, ""}, hotkey, 127, repeat, held});
    }

    // Lets the delay of a timer end, also of one that is not running.
    void expire(Timer timer) {
        timers.erase(timer);
        controller.timer_expired(timer);
    }

    // The requests since the last call without the clearing of the primary selection, which has its own tests.
    Lines take() {
        Lines lines = std::exchange(log, {});
        std::erase(lines, "clear primary");
        return lines;
    }

private:
    std::vector<std::pair<FieldId, std::string>> late_;
};

constexpr Hotkey kHotkeys[] = {Hotkey::ConvertWord, Hotkey::ConvertSelection, Hotkey::InvertCase,
                               Hotkey::Transliterate, Hotkey::NumberToWords};

// A host where the word `ghbdtn` was typed and the last word hotkey pressed: `привет` waits.
void convert_typed_word(Host& host) {
    host.type("ghbdtn");
    host.press_hotkey(Hotkey::ConvertWord);
    host.take();
}

}  // namespace

TEST_CASE("Last word hotkey converts the typed word") {
    Host host;
    host.type("ghbdtn");
    host.take();
    CHECK(host.press_hotkey(Hotkey::ConvertWord));
    CHECK(host.take() == Lines{"erase 6", "layout ru"});
    CHECK(host.timers == std::map<Timer, std::chrono::microseconds>{{Timer::Commit, 30ms}});
    host.expire(Timer::Commit);
    CHECK(host.take() == Lines{"commit привет"});
}

TEST_CASE("Last word hotkey again restores the typed word") {
    Host host;
    convert_typed_word(host);
    host.expire(Timer::Commit);
    host.take();
    host.press_hotkey(Hotkey::ConvertWord);
    host.expire(Timer::Commit);
    CHECK(host.take() == Lines{"erase 6", "layout us", "commit ghbdtn"});
}

TEST_CASE("Last word hotkey in an unknown layout does nothing") {
    Host host;
    host.active_layout = std::nullopt;
    host.type("ghbdtn");
    host.take();
    CHECK(host.press_hotkey(Hotkey::ConvertWord));
    host.expire(Timer::Commit);
    CHECK(host.take().empty());
}

TEST_CASE("Next key press commits the waiting text first") {
    Host host;
    convert_typed_word(host);
    CHECK_FALSE(host.press_character("a"));
    CHECK(host.take() == Lines{"commit привет", "key a"});
    host.expire(Timer::Commit);
    CHECK(host.take().empty());
}

TEST_CASE("Only the focus loss of the same field commits the waiting text") {
    Host host;
    convert_typed_word(host);
    host.controller.focus_out(kOther);
    CHECK(host.take().empty());
    host.controller.focus_out(kField);
    CHECK(host.take() == Lines{"commit привет"});
}

TEST_CASE("Vanished field gets no text") {
    Host host;
    convert_typed_word(host);
    REQUIRE(host.timers.contains(Timer::Commit));
    host.vanished.insert(kField);
    host.expire(Timer::Commit);
    CHECK(host.take().empty());
}

TEST_CASE("Reset caused by the own layout switch is ignored") {
    Host host;
    host.reset_on_switch = true;
    convert_typed_word(host);
    host.expire(Timer::Commit);
    host.take();
    host.press_hotkey(Hotkey::ConvertWord);
    host.expire(Timer::Commit);
    CHECK(host.take() == Lines{"erase 6", "layout us", "commit ghbdtn"});
}

TEST_CASE("Character committed for a tracked key counts once") {
    Host host;
    host.active_layout = Layout::Ru;
    for (const char* letter : {"п", "р", "и", "в", "е", "т"}) {
        host.press_character(letter);
        host.controller.committed(kField, letter);
    }
    host.take();
    host.press_hotkey(Hotkey::ConvertWord);
    host.expire(Timer::Commit);
    CHECK(host.take() == Lines{"erase 6", "layout us", "commit ghbdtn"});
}

TEST_CASE("Reset from outside forgets the word") {
    Host host;
    host.type("ghbdtn");
    host.controller.reset();
    host.take();
    host.press_hotkey(Hotkey::ConvertWord);
    host.expire(Timer::Commit);
    CHECK(host.take() == Lines{"layout ru"});
}

TEST_CASE("Nothing is consumed or tracked where Punto is off") {
    Host host;
    bool disabled = false;
    SECTION("disabled") {
        disabled = true;
        host.controller.configure({.enabled = false, .excluded_programs = {}});
    }
    SECTION("excluded program") {
        host.program_name = "org.kde.kate";
        host.controller.configure({.enabled = true, .excluded_programs = {"kate"}});
    }
    host.log.clear();
    host.held_report = Report{"ghbdtn", 6, 0};
    host.type("ghbdtn");
    host.controller.committed(kField, "ghbdtn");
    CHECK(host.log == Lines{"key g", "key h", "key b", "key d", "key t", "key n"});
    host.log.clear();
    for (const auto hotkey : kHotkeys) {
        CHECK_FALSE(host.press_hotkey(hotkey, {.alt = true}));
        host.controller.release({});
        host.expire(Timer::Undo);
        host.expire(Timer::Commit);
    }
    host.controller.reported(kField);
    host.controller.focus_out(kField);
    host.controller.focus_in(kField);
    CHECK(host.log == Lines(5, "key "));

    // Nothing between these keys and the hotkey forgets them, except the new settings.
    host.type("ghbdtn");
    host.controller.committed(kField, "ghbdtn");
    host.program_name = "app";
    if (disabled) {
        host.controller.configure({});
    }
    host.take();
    host.press_hotkey(Hotkey::ConvertWord);
    host.expire(Timer::Commit);
    CHECK(host.take() == Lines{"layout ru"});
}

TEST_CASE("Program of the latest key press is remembered everywhere") {
    Host host;
    CHECK(host.controller.last_program().empty());
    host.controller.configure({.enabled = true, .excluded_programs = {"excluded"}});
    host.program_name = "excluded";
    host.press_character("a");
    CHECK(host.controller.last_program() == "excluded");
    host.program_name = "other";
    host.controller.focus_out(kField);
    host.controller.focus_in(kOther);
    CHECK(host.controller.last_program() == "excluded");
    host.program_name.clear();
    host.press_character("a");
    CHECK(host.controller.last_program().empty());
}

TEST_CASE("New settings finish a conversion and forget the rest") {
    Host host;
    convert_typed_word(host);
    host.controller.configure({.enabled = false, .excluded_programs = {}});
    CHECK(host.take() == Lines{"commit привет"});
    host.expire(Timer::Commit);
    CHECK(host.take().empty());
    host.controller.configure({});
    host.press_hotkey(Hotkey::ConvertWord);
    host.expire(Timer::Commit);
    CHECK(host.take() == Lines{"layout us"});
}
