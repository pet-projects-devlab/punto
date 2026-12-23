#include "fakes.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace punto::ibus;
using namespace punto::ibus::test;
using namespace std::chrono_literals;

namespace {

constexpr std::uint32_t kAltL = 0xFFE9;
constexpr std::uint32_t kControlL = 0xFFE3;
constexpr std::uint32_t kSuperL = 0xFFEB;
constexpr std::uint32_t kShiftL = 0xFFE1;
constexpr std::uint32_t kTab = 0xFF09;
constexpr std::uint32_t kReturn = 0xFF0D;

// A queue with a focused field and the host that carries out its output.
struct Fixture {
    FakeHost host;
    OutputQueue queue{host};

    explicit Fixture(EraseWay way = EraseWay::BackSpaces) { queue.focus_in(way); }

    // As the adapter does at the end of an event.
    void report(const punto::Report& report) {
        queue.reported(report);
        queue.flush();
    }
    void report(const std::string& text) { report(at_end(text)); }
    void replace(std::size_t count, const std::string& text) {
        queue.erase(count, 30ms);
        queue.commit(text);
        queue.flush();
    }
    // Lets the wait end when it is as long as expected.
    bool wait_of(std::chrono::milliseconds expected) {
        if (host.wait != expected) {
            return false;
        }
        host.time += expected;
        host.wait.reset();
        queue.wait_expired();
        queue.flush();
        return true;
    }
    // The field loses the focus while a replacement waits and returns after `away` with `text`.
    void leave_and_return(std::chrono::seconds away, const std::string& text) {
        queue.focus_out();
        host.time += away;
        queue.focus_in(EraseWay::BackSpaces);
        report(text);
    }
};

}  // namespace

TEST_CASE("Text waits for the confirmed erasing") {
    Fixture f;
    f.report("ghbdtn");
    f.replace(6, "привет");
    CHECK(f.host.take() == Lines{"backspace 6"});
    f.report("ghbdt");
    f.report("gh");
    CHECK(f.host.take().empty());
    CHECK_FALSE(f.queue.idle());
    f.report("");
    CHECK(f.host.take() == Lines{"commit привет"});
    CHECK(f.queue.idle());
    CHECK_FALSE(f.host.wait);

    SECTION("positions are code points") {
        // An emoji outside the BMP and a letter with a combining accent.
        const std::string before = "\U0001F600 e\u0301 ";
        f.report(before + "ghb");
        f.replace(3, "при");
        f.host.take();
        f.report(before + "g");
        CHECK(f.host.take().empty());
        f.report(before);
        CHECK(f.host.take() == Lines{"commit при"});
    }
    SECTION("text behind the cursor stays") {
        f.report(punto::Report{"ghb end", 3, 3});
        f.replace(3, "при");
        f.host.take();
        f.report(punto::Report{" end", 4, 4});
        f.report(punto::Report{" end", 0, 4});  // selected
        CHECK(f.host.take().empty());
        f.report(punto::Report{" end", 0, 0});
        CHECK(f.host.take() == Lines{"commit при"});
    }
}

TEST_CASE("Late reports still confirm the erasing") {
    Fixture f;
    f.report("ab ghb");
    f.replace(6, "привет");
    f.report("ab ghbdtn");
    f.report("ab ghb");
    CHECK(f.host.take() == Lines{"backspace 6"});
    f.report("ab ");
    CHECK(f.host.take() == Lines{"commit привет"});
}

TEST_CASE("Application that never confirms gets the text after the limit") {
    Fixture f;
    f.report("ghbdtn");
    f.replace(6, "привет");
    CHECK(f.host.take() == Lines{"backspace 6"});
    CHECK(f.wait_of(250ms));
    CHECK(f.host.take() == Lines{"commit привет"});
    CHECK(f.queue.idle());

    SECTION("a late confirmation changes nothing") {
        f.report("");
        f.queue.wait_expired();
        f.queue.flush();
        CHECK(f.host.take().empty());
    }
}

TEST_CASE("Long erasing is sent in portions") {
    Fixture f;
    f.report(std::string(120, 'f'));
    f.replace(120, "привет");
    CHECK(f.host.take() == Lines{"backspace 50"});
    CHECK(f.queue.hold(press('x', "x")));
    f.report(std::string(71, 'f'));
    CHECK(f.host.take().empty());
    f.report(std::string(70, 'f'));
    CHECK(f.host.take() == Lines{"backspace 50"});
    SECTION("confirmed") {
        f.report(std::string(20, 'f'));
        CHECK(f.host.take() == Lines{"backspace 20"});
        f.report("");
    }
    SECTION("or after the limit") {
        CHECK(f.wait_of(250ms));
        CHECK(f.host.take() == Lines{"backspace 20"});
        CHECK(f.wait_of(250ms));
    }
    CHECK(f.host.take() == Lines{"commit приветx"});
    CHECK(f.queue.idle());
}

TEST_CASE("Field without reports gets the text after the commit delay") {
    Fixture f;
    SECTION("no report") {}
    SECTION("only empty text") { f.report(""); }
    f.replace(6, "привет");
    CHECK(f.host.take() == Lines{"backspace 6"});

    SECTION("nothing arrives") {
        CHECK(f.wait_of(30ms));
        CHECK(f.host.take() == Lines{"commit привет"});
    }
    SECTION("the first text that is not empty makes the limit the long one") {
        f.host.time += 20ms;
        f.report("ghbdtn");
        CHECK(f.host.take().empty());
        CHECK(f.host.wait == 230ms);
        f.report("");
        CHECK(f.host.take() == Lines{"commit привет"});
    }
}

TEST_CASE("Keys pressed during the wait follow the text") {
    Fixture f;
    f.report("ghbdtn");
    CHECK_FALSE(f.queue.hold(press('z', "z")));
    f.replace(6, "привет");
    f.host.take();
    std::string expected = "commit привет";
    bool released = true;

    SECTION("characters join the text") {
        for (const auto& key : {press(kShiftL), press('A', "A", key_state::kShift),
                                release('A', "A", key_state::kShift), release(kShiftL), press('b', "b"),
                                release('b', "b")}) {
            CHECK(f.queue.hold(key));
        }
        expected += "Ab";
    }
    SECTION("every press of a held key") {
        for (int i = 0; i < 3; ++i) {
            CHECK(f.queue.hold(press('a', "a")));
        }
        expected += "aaa";
        released = false;
    }
    SECTION("the release of a held key stays behind its press, also with Ctrl") {
        CHECK(f.queue.hold(press('a', "a")));
        CHECK(f.queue.hold(release('a', "a", key_state::kControl)));
        expected += "a";
    }
    SECTION("a release whose press passed before the wait passes, too") {
        CHECK_FALSE(f.queue.hold(release('z', "z")));
    }
    CHECK(f.host.take().empty());
    f.report("");
    CHECK(f.host.take() == Lines{expected});
    // The application never saw a press that went out as text.
    CHECK(f.queue.hold(release('a', "a")) == !released);
    CHECK_FALSE(f.queue.hold(press('a', "a")));
    CHECK_FALSE(f.queue.hold(release('a', "a")));
    CHECK(f.host.take().empty());
}

TEST_CASE("Keys after Enter follow as keys") {
    Fixture f;
    f.report("ghbdtn");
    f.replace(6, "привет");
    f.host.take();
    for (const auto& key : {press('a', "a"), release('a', "a"), press(kReturn), release(kReturn), press('b', "b"),
                            release('b', "b"), press(kShiftL), press('C', "C", key_state::kShift),
                            release('C', "C", key_state::kShift), release(kShiftL, "", key_state::kShift)}) {
        CHECK(f.queue.hold(key));
    }
    f.report("");
    CHECK(f.host.take() == Lines{"commit приветa", "key ff0d", "release ff0d", "key b", "release b", "key C",
                                 "release C"});
    CHECK(f.host.states == std::vector<std::uint32_t>{0, key_state::kRelease, 0, key_state::kRelease, key_state::kShift,
                                                    key_state::kShift | key_state::kRelease});

    SECTION("until nothing is held any more") {
        f.report("ghbdtn");
        f.replace(6, "привет");
        CHECK(f.queue.hold(press('a', "a")));
        f.host.take();
        f.report("");
        CHECK(f.host.take() == Lines{"commit приветa"});
    }
}

TEST_CASE("Joined text keeps the size limit") {
    const std::string text(3899, 'f');
    Fixture f;
    f.report("ghbdtn");
    f.replace(6, text);
    f.host.take();
    for (const char* letter : {"a", "b"}) {
        CHECK(f.queue.hold(press(static_cast<unsigned char>(*letter), letter)));
        CHECK(f.queue.hold(release(static_cast<unsigned char>(*letter), letter)));
    }
    f.report("");
    CHECK(f.host.take() == Lines{"commit " + text + "a", "key b", "release b"});
}

TEST_CASE("Shortcuts pass during the wait") {
    Fixture f;
    f.report("ghbdtn");
    f.replace(6, "привет");
    f.host.take();
    CHECK_FALSE(f.queue.idle());
    for (const auto& key :
         {press(kAltL), press(kTab, "", key_state::kAlt), release(kTab, "", key_state::kAlt),
          release(kAltL, "", key_state::kAlt), press(kSuperL), press(' ', " ", key_state::kSuper),
          press(' ', " ", key_state::kMod4), press(kControlL), press('s', "s", key_state::kControl),
          release(kControlL, "", key_state::kControl), release('s', "s")}) {
        CAPTURE(key.keyval, key.state);
        CHECK_FALSE(f.queue.hold(key));
    }
    CHECK(f.host.take().empty());
}

TEST_CASE("Terminal gets erasing and text in one commit") {
    Fixture f(EraseWay::InCommit);
    f.replace(6, "привет");
    CHECK(f.host.take() == Lines{"commit \x7f\x7f\x7f\x7f\x7f\x7fпривет"});
    CHECK(f.queue.idle());
}

TEST_CASE("XWayland field is erased directly") {
    Fixture f(EraseWay::Direct);
    f.report("ghbdtn");
    f.replace(6, "привет");
    CHECK(f.host.take() == Lines{"delete 6", "commit привет"});
    CHECK(f.queue.idle());
}

TEST_CASE("Focus lost before the erasing changes nothing") {
    Fixture f;
    f.report("ab ghbdtn");
    SECTION("before the text is known") {
        f.queue.erase(6, 30ms);
        CHECK(f.host.take().empty());
        f.queue.focus_out();
        f.queue.commit("привет");  // the controller hears of the focus loss later
    }
    SECTION("while no replacement may start") {
        f.queue.pause(true);
        f.replace(6, "привет");
        f.queue.focus_out();
        f.queue.pause(false);
    }
    f.queue.wait_expired();
    f.queue.focus_in(EraseWay::BackSpaces);
    f.report("ab ");
    CHECK(f.host.take().empty());
    CHECK(f.queue.idle());
}

TEST_CASE("Kept text does not reach another field") {
    Fixture f;
    f.report("ab ghbdtn");
    f.replace(6, "привет");
    f.host.take();
    f.queue.focus_out();
    CHECK_FALSE(f.host.wait);
    f.queue.wait_expired();
    for (const std::string text : {"xyz", ""}) {
        f.queue.focus_in(EraseWay::BackSpaces);
        f.report(text);
        f.queue.focus_out();
    }
    CHECK(f.host.take().empty());

    SECTION("nor its own one after a key press") {
        f.queue.focus_in(EraseWay::BackSpaces);
        CHECK_FALSE(f.queue.hold(press('q', "q")));
        f.report("ab ");
        CHECK(f.host.take().empty());
    }
    SECTION("nor one with the cursor elsewhere") {
        f.queue.focus_in(EraseWay::BackSpaces);
        f.report(punto::Report{"ab ", 1, 1});
        CHECK(f.host.take().empty());
    }
}

TEST_CASE("Empty expected text is never matched") {
    Fixture f;
    f.report("ghbdtn");
    f.replace(6, "привет");
    f.host.take();
    f.leave_and_return(1s, "");
    CHECK(f.host.take().empty());
}

TEST_CASE("Kept text is inserted when the field comes back") {
    Fixture f;
    f.report("ab ghbdtn");
    f.replace(6, "привет");
    f.report("ab ghbd");
    CHECK(f.queue.hold(press('x', "x")));
    CHECK(f.queue.hold(release('x', "x")));
    CHECK(f.queue.hold(press(0xFF08)));  // BackSpace
    f.host.take();
    f.queue.focus_out();

    SECTION("after the text left from another field") {
        f.host.time += 60s;
        f.queue.focus_in(EraseWay::BackSpaces);
        f.report("xyz");
        CHECK(f.host.take().empty());
        f.report("ab ");
        CHECK(f.host.take() == Lines{"commit приветx"});
        f.report("ab ");
        f.leave_and_return(1s, "ab ");
        CHECK(f.host.take().empty());
    }
    SECTION("the newer text replaces the older one") {
        f.queue.focus_in(EraseWay::BackSpaces);
        f.report("cd ghb");
        f.replace(3, "при");
        f.host.take();
        f.leave_and_return(1s, "ab ");
        CHECK(f.host.take().empty());
        f.leave_and_return(1s, "cd ");
        CHECK(f.host.take() == Lines{"commit при"});
    }
}

TEST_CASE("Focus lost between portions puts the erased text back") {
    const auto field = [](std::size_t letters) {
        std::string text = "ab ";
        for (std::size_t i = 0; i < letters; ++i) {
            text += "ы";
        }
        return punto::Report{text + " end", letters + 3, letters + 3};
    };
    Fixture f;
    f.report(field(60));
    f.replace(60, "other");
    CHECK(f.queue.hold(press('x', "x")));
    f.queue.focus_out();
    f.host.take();
    f.host.time += 5s;
    f.queue.focus_in(EraseWay::BackSpaces);
    f.report(field(10));
    std::string erased;
    for (int i = 0; i < 50; ++i) {
        erased += "ы";
    }
    CHECK(f.host.take() == Lines{"commit " + erased + "x"});
}

TEST_CASE("Only the started replacement is kept") {
    Fixture f;
    f.report("ab ghbdtn");
    f.replace(6, "привет");
    f.queue.commit(" long");  // the rest of a text committed in pieces
    f.replace(11, "ghbdtn");
    f.host.take();
    f.leave_and_return(1s, "ab ");
    CHECK(f.host.take() == Lines{"commit привет long"});
}

TEST_CASE("Kept text expires") {
    Fixture f;
    f.report("ab ghbdtn");
    f.replace(6, "привет");
    f.host.take();
    f.leave_and_return(61s, "ab ");
    CHECK(f.host.take().empty());
}
