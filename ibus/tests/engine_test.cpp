#include "client.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

using namespace punto::ibus::test;
using namespace std::chrono_literals;

namespace {

const std::string kShell = "gnome-shell";
const std::string kGtk = "gtk3-im:app";

// More than the longest wait of the engine.
constexpr auto kSettled = 350ms;

// Converts a word and leaves its field before the application has handled the BackSpaces.
void leave_during_the_wait(Client& client) {
    client.focus_in();
    REQUIRE(activate("punto-us"));
    const Extension extension;
    client.type("ab ghbdtn");
    client.hotkey();
    client.focus_out();
    run_for(kSettled);
    CHECK(client.text == "ab ");
    CHECK(client.commits().empty());
}

}  // namespace

TEST_CASE("Both engines are offered with their layouts") {
    struct Engine {
        std::string name, language, layout;
        bool operator==(const Engine&) const = default;
    };
    std::map<std::string, Engine> offered;
    GList* list = ibus_bus_list_engines(bus());
    for (GList* item = list; item != nullptr; item = item->next) {
        auto* engine = IBUS_ENGINE_DESC(item->data);
        offered[ibus_engine_desc_get_name(engine)] =
            Engine{ibus_engine_desc_get_longname(engine), ibus_engine_desc_get_language(engine),
                   ibus_engine_desc_get_layout(engine)};
    }
    g_list_free_full(list, g_object_unref);
    CHECK(offered["punto-us"] == Engine{"Punto English", "en", "us"});
    CHECK(offered["punto-ru"] == Engine{"Punto Russian", "ru", "ru"});

    Client client(kShell);
    client.focus_in();
    CHECK(activate("punto-us"));
    CHECK(activate("punto-ru"));
}

TEST_CASE("Hotkey converts the typed word") {
    const auto name = GENERATE(kShell, kGtk);
    CAPTURE(name);
    Client client(name);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    const Extension extension;
    CHECK(client.type("ab ghbdtn"));
    CHECK(client.text == "ab ghbdtn");
    CHECK(client.hotkey());
    CHECK(run_until([&] { return client.text == "ab привет"; }));
    CHECK(client.hotkey());
    CHECK(run_until([&] { return client.text == "ab ghbdtn"; }));
    CHECK(client.deletions() == (name == kShell ? 0 : 2));
}

TEST_CASE("Text waits for the confirmed erasing") {
    Client client(kShell, 100ms);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    const Extension extension;
    client.type("ab ghbdtn");
    client.hotkey();
    run_for(50ms);
    CHECK(client.commits().empty());
    CHECK(run_until([&] { return !client.commits().empty(); }));
    CHECK(client.text == "ab привет");
}

TEST_CASE("Keys pressed during the wait follow the text") {
    Client client(kShell, 100ms);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    const Extension extension;
    client.type("ghbdtn");
    client.hotkey();
    CHECK_FALSE(client.key(IBUS_KEY_Shift_L, 0));
    CHECK_FALSE(client.tap(IBUS_KEY_A, IBUS_SHIFT_MASK));
    CHECK_FALSE(client.key(IBUS_KEY_Shift_L, IBUS_SHIFT_MASK | IBUS_RELEASE_MASK));
    CHECK_FALSE(client.tap(IBUS_KEY_b));
    CHECK(client.text == "ghbdtn");
    CHECK(run_until([&] { return client.text == "приветAb"; }));
    CHECK(client.commits() == std::vector<std::string>{"приветAb"});
}

TEST_CASE("Wayland applications are never asked to delete text") {
    Client client(kShell, GENERATE(0ms, 100ms, 300ms), GENERATE(Client::Reports::All, Client::Reports::None));
    client.focus_in();
    REQUIRE(activate("punto-us"));
    const Extension extension;
    const bool terminal = GENERATE(true, false);
    if (terminal) {
        client.purpose(IBUS_INPUT_PURPOSE_TERMINAL);
    }
    client.type("ghbdtn");
    client.hotkey();
    run_for(kSettled);
    client.hotkey();
    run_for(kSettled);
    CHECK(client.deletions() == 0);
    CHECK(client.commits().size() == 2);
    if (terminal) {
        CHECK(client.commits().at(0) == "\x7f\x7f\x7f\x7f\x7f\x7fпривет");
        CHECK(client.text == "ghbdtn");
    }
}


TEST_CASE("Kept text does not reach another field") {
    Client client(kShell, 200ms);
    leave_during_the_wait(client);
    client.focus_in("xyz");
    run_for(kSettled);
    CHECK(client.commits().empty());
    CHECK(client.text == "xyz");
}

TEST_CASE("Kept text is inserted when the field comes back") {
    Client client(kShell, 200ms);
    leave_during_the_wait(client);
    client.focus_in("ab ");
    CHECK(run_until([&] { return client.text == "ab привет"; }));
    run_for(kSettled);
    CHECK(client.commits().size() == 1);
    CHECK(client.deletions() == 0);
}

TEST_CASE("Engine destroyed while a replacement waits") {
    Client client(kShell, 200ms);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    const Extension extension;
    client.type("ghbdtn");
    client.hotkey();
    REQUIRE(activate("punto-ru"));
    run_for(kSettled);
    // The program still works.
    REQUIRE(activate("punto-us"));
    client.focus_out();
    client.focus_in();
    client.type("ghbdtn");
    client.hotkey();
    CHECK(run_until([&] { return client.text == "привет"; }));
    CHECK(client.deletions() == 0);
}

TEST_CASE("Application focused after the engine became active reports its text") {
    {
        Client earlier(kShell);
        earlier.focus_in();
        REQUIRE(activate("punto-us"));
    }
    // Nobody has the focus now, as at the start of a session.
    Client client(kShell, 100ms);
    client.focus_in();
    run_for(30ms);
    const Extension extension;
    client.type("ab ghbdtn");
    client.hotkey();
    CHECK(run_until([&] { return !client.commits().empty(); }));
    CHECK(client.text == "ab привет");
}
