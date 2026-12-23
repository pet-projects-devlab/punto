#include "client.hpp"

#include <catch2/catch_test_macros.hpp>

#include <gio/gio.h>

#include <csignal>
#include <string>
#include <vector>

using namespace punto::ibus::test;
using namespace std::chrono_literals;

namespace {

const std::string kShell = "gnome-shell";
const std::string kGtk = "gtk3-im:app";
const std::string kNotAttached = "org.punto.IBus1.Error.NotAttached";

// Converts the word `ghbdtn`; true when the text of the field ends with the converted word.
bool converts(Client& client) {
    client.type("ghbdtn");
    client.hotkey();
    return run_until([&] { return client.text.ends_with("привет"); }, 600ms);
}

}  // namespace

TEST_CASE("Only the attached caller is served") {
    Client client(kShell);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    Caller first;
    Caller second;
    CHECK(first.call("SetProgram", "gedit") == kNotAttached);
    CHECK(first.call("Attach").empty());
    CHECK(first.call("SetProgram", "gedit").empty());
    CHECK(second.call("Attach").empty());
    CHECK(first.call("SetProgram", "gedit") == kNotAttached);
    CHECK(first.answer(1, "text") == kNotAttached);
    CHECK(second.call("SetProgram", "firefox").empty());

    CHECK(converts(client));
    CHECK(run_until([&] { return !second.switches.empty(); }));
    // The Shell activates the engine asked for; the word survives that.
    REQUIRE(activate("punto-ru"));
    CHECK(client.hotkey());
    CHECK(run_until([&] { return client.text == "ghbdtn" && second.switches.size() == 2; }));
    CHECK(second.switches == std::vector<std::string>{"punto-ru", "punto-us"});
    CHECK(first.switches.empty());
}

TEST_CASE("Facts end with the extension") {
    GSettings* settings = g_settings_new("org.punto.ibus");
    const char* excluded[] = {"gedit", nullptr};
    g_settings_set_strv(settings, "excluded-programs", excluded);
    g_settings_sync();
    run_for(300ms);  // the program watches the file of the settings
    Client client(kGtk);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    Caller watcher;
    Caller extension;
    CHECK(extension.call("Attach").empty());
    CHECK(extension.call("SetProgram", "gedit").empty());
    CHECK(client.type("ghbdtn "));
    CHECK(client.tap(IBUS_KEY_Pause));
    extension.leave();
    run_for(50ms);

    CHECK(converts(client));
    run_for(50ms);
    CHECK(watcher.switches.empty());
    // No switch is waited for: the next conversion starts at once.
    CHECK(client.hotkey());
    CHECK(run_until([&] { return client.text == "ghbdtn ghbdtn"; }, 300ms));
    g_settings_reset(settings, "excluded-programs");
    g_settings_sync();
    g_object_unref(settings);
}

TEST_CASE("Selection is asked for over the bus") {
    Client client(kShell);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    Caller watcher;
    Caller extension;
    CHECK(extension.call("Attach").empty());
    CHECK(extension.call("SetProgram", "gedit").empty());
    client.type("ab ghbdtn");
    CHECK_FALSE(client.tap(IBUS_KEY_Pause, IBUS_SHIFT_MASK));
    CHECK(run_until([&] { return !extension.reads.empty(); }));
    CHECK(client.commits().empty());
    REQUIRE(extension.reads.size() == 1);
    CHECK(extension.answer(extension.reads[0], "ghbdtn").empty());
    CHECK(run_until([&] { return !extension.switches.empty() && !client.commits().empty(); }));
    CHECK(client.commits() == std::vector<std::string>{"привет"});
    CHECK(extension.switches == std::vector<std::string>{"punto-ru"});
    REQUIRE(activate("punto-ru"));

    client.purpose(IBUS_INPUT_PURPOSE_TERMINAL);
    CHECK_FALSE(client.tap(IBUS_KEY_Pause, IBUS_SHIFT_MASK));
    CHECK(run_until([&] { return !extension.refusals.empty(); }));
    CHECK(extension.refusals == std::vector<std::string>{"program"});
    CHECK(extension.reads.size() == 1);
    CHECK(watcher.reads.empty());
    CHECK(watcher.refusals.empty());
}

TEST_CASE("Setting switches the engine off and on") {
    GSettings* settings = g_settings_new("org.punto.ibus");
    const auto set_enabled = [&](bool enabled) {
        g_settings_set_boolean(settings, "enabled", enabled ? TRUE : FALSE);
        g_settings_sync();
        run_for(300ms);  // the program watches the file of the settings
    };
    Client client(kGtk);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    set_enabled(false);
    CHECK(client.type("ghbdtn"));
    CHECK(client.tap(IBUS_KEY_Pause));
    set_enabled(true);
    client.hotkey();
    run_for(100ms);
    CHECK(client.text == "ghbdtn");
    CHECK(client.commits().empty());
    CHECK(converts(client));
    g_settings_reset(settings, "enabled");
    g_settings_sync();
    g_object_unref(settings);
}

TEST_CASE("Missing schema means enabled") {
    Client client(kShell);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    // Replaces the program ibus-daemon started by one that finds no schema.
    Caller caller;
    REQUIRE(run_until([&] { return caller.engine_process() != 0; }));
    kill(caller.engine_process(), SIGTERM);
    REQUIRE(run_until([&] { return caller.engine_process() == 0; }));

    gchar** environment = g_environ_unsetenv(g_get_environ(), "GSETTINGS_SCHEMA_DIR");
    std::string program = PUNTO_IBUS_PROGRAM;
    std::string option = "--ibus";
    gchar* arguments[] = {program.data(), option.data(), nullptr};
    GPid started = 0;
    REQUIRE(g_spawn_async(nullptr, arguments, environment, G_SPAWN_DEFAULT, nullptr, nullptr, &started, nullptr));
    g_strfreev(environment);
    CHECK(run_until([&] { return caller.engine_process() == started; }));

    client.focus_out();
    client.focus_in();
    REQUIRE(activate("punto-us"));
    const Extension extension;
    CHECK(converts(client));
    kill(started, SIGTERM);
    CHECK(run_until([&] { return caller.engine_process() == 0; }));
}

TEST_CASE("Detached caller is not served") {
    Client client(kGtk);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    Caller extension;
    Caller other;
    CHECK(other.call("Detach") == kNotAttached);
    CHECK(extension.call("Attach").empty());
    CHECK(other.call("Detach") == kNotAttached);
    CHECK(extension.call("SetProgram", "gedit").empty());
    CHECK(extension.call("Detach").empty());
    CHECK(extension.call("SetProgram", "gedit") == kNotAttached);
    CHECK(extension.call("Detach") == kNotAttached);

    CHECK(converts(client));
    // No switch is waited for: the next conversion starts at once.
    CHECK(client.hotkey());
    CHECK(run_until([&] { return client.text == "ghbdtn"; }, 300ms));
    CHECK(extension.switches.empty());
}
