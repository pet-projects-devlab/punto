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

// A queue with a focused field and the host that carries out its output.
struct Fixture {
    FakeHost host;
    OutputQueue queue{host};

    explicit Fixture(EraseWay way = EraseWay::BackSpaces) { queue.focus_in(way); }

    void replace(std::size_t count, const std::string& text) {
        queue.erase(count, 30ms);
        queue.commit(text);
    }
    void report(const std::string& text) { queue.reported(at_end(text)); }
    // Lets the wait end when it is as long as expected.
    bool wait_of(std::chrono::milliseconds expected) {
        if (host.wait != expected) {
            return false;
        }
        host.time += expected;
        host.wait.reset();
        queue.wait_expired();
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
        f.queue.reported({"ghb end", 3, 3});
        f.replace(3, "при");
        f.host.take();
        f.queue.reported({" end", 4, 4});
        f.queue.reported({" end", 0, 4});  // selected
        CHECK(f.host.take().empty());
        f.queue.reported({" end", 0, 0});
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
        CHECK(f.host.take().empty());
    }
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
    Lines expected{"commit привет"};

    SECTION("presses and releases in their order") {
        for (const auto& key : {press(kShiftL), press('A', "A", key_state::kShift),
                                release('A', "A", key_state::kShift), release(kShiftL), press('b', "b"),
                                release('b', "b")}) {
            CHECK(f.queue.hold(key));
        }
        for (const char* line : {"key ffe1", "key A", "release A", "release ffe1", "key b", "release b"}) {
            expected.emplace_back(line);
        }
    }
    SECTION("every press of a held key") {
        for (int i = 0; i < 3; ++i) {
            CHECK(f.queue.hold(press('a', "a")));
            expected.emplace_back("key a");
        }
    }
    SECTION("the release of a held key stays behind its press, also with Ctrl") {
        CHECK(f.queue.hold(press('a', "a")));
        CHECK(f.queue.hold(release('a', "a", key_state::kControl)));
        expected.insert(expected.end(), {"key a", "release a"});
    }
    CHECK(f.host.take().empty());
    f.report("");
    CHECK(f.host.take() == expected);
    CHECK_FALSE(f.queue.hold(press('c', "c")));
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
          release('s', "s", key_state::kControl), release(kControlL, "", key_state::kControl)}) {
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
