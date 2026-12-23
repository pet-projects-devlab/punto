#include "client.hpp"

#include <catch2/catch_test_macros.hpp>

#include <gio/gio.h>

#include <csignal>
#include <string>
#include <vector>

using namespace punto::ibus::test;
using namespace std::chrono_literals;

namespace {

constexpr const char* kName = "org.punto.IBus";
const std::string kShell = "gnome-shell";
const std::string kNotAttached = "org.punto.IBus1.Error.NotAttached";

// A program on the session bus that calls the engine, as the Shell extension will.
class Caller {
public:
    Caller()
        : connection_(g_dbus_connection_new_for_address_sync(
              g_getenv("DBUS_SESSION_BUS_ADDRESS"),
              static_cast<GDBusConnectionFlags>(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
                                                G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
              nullptr, nullptr, nullptr)) {
        REQUIRE(connection_ != nullptr);
        g_dbus_connection_signal_subscribe(connection_, nullptr, "org.punto.IBus1", "SwitchEngine",
                                           "/org/punto/IBus", nullptr, G_DBUS_SIGNAL_FLAGS_NONE, on_switch,
                                           this, nullptr);
    }
    ~Caller() { leave(); }
    Caller(const Caller&) = delete;
    Caller& operator=(const Caller&) = delete;

    void leave() {
        if (connection_ != nullptr) {
            g_dbus_connection_close_sync(connection_, nullptr, nullptr);
            g_clear_object(&connection_);
        }
    }
    // Name of the error of the call, empty when it succeeded.
    std::string call(const char* method, const char* argument = nullptr) {
        return call(kName, "/org/punto/IBus", "org.punto.IBus1", method, argument, nullptr);
    }
    // Process of the engine program; 0 while it does not have its name.
    GPid engine_process() {
        guint32 process = 0;
        call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
             "GetConnectionUnixProcessID", kName, &process);
        return static_cast<GPid>(process);
    }

    std::vector<std::string> switches;

private:
    static void on_switch(GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*,
                          GVariant* arguments, gpointer data) {
        const gchar* engine = nullptr;
        g_variant_get(arguments, "(&s)", &engine);
        static_cast<Caller*>(data)->switches.emplace_back(engine);
    }
    std::string call(const char* name, const char* path, const char* interface, const char* method,
                     const char* argument, guint32* result) {
        GError* error = nullptr;
        GVariant* reply = g_dbus_connection_call_sync(
            connection_, name, path, interface, method,
            argument != nullptr ? g_variant_new("(s)", argument) : nullptr, nullptr, G_DBUS_CALL_FLAGS_NONE,
            2000, nullptr, &error);
        std::string failure;
        if (error != nullptr) {
            gchar* remote = g_dbus_error_get_remote_error(error);
            failure = remote != nullptr ? remote : error->message;
            g_free(remote);
            g_error_free(error);
        }
        if (reply != nullptr) {
            if (result != nullptr) {
                g_variant_get(reply, "(u)", result);
            }
            g_variant_unref(reply);
        }
        return failure;
    }

    GDBusConnection* connection_;
};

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
    CHECK(first.call("SetPrimarySelection", "text") == kNotAttached);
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
    Client client(kShell);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    Caller watcher;
    Caller extension;
    CHECK(extension.call("Attach").empty());
    CHECK(extension.call("SetProgram", "gedit").empty());
    CHECK(extension.call("SetPrimarySelection", "text").empty());
    extension.leave();
    run_for(50ms);

    CHECK(converts(client));
    run_for(50ms);
    CHECK(watcher.switches.empty());
    // No switch is waited for: the next conversion starts at once.
    CHECK(client.hotkey());
    CHECK(run_until([&] { return client.text == "ghbdtn"; }, 300ms));
}

TEST_CASE("Setting switches the engine off and on") {
    GSettings* settings = g_settings_new("org.punto.ibus");
    const auto set_enabled = [&](bool enabled) {
        g_settings_set_boolean(settings, "enabled", enabled ? TRUE : FALSE);
        g_settings_sync();
        run_for(300ms);  // the program watches the file of the settings
    };
    Client client(kShell);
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
    CHECK(converts(client));
    kill(started, SIGTERM);
    CHECK(run_until([&] { return caller.engine_process() == 0; }));
}

TEST_CASE("Detached caller is not served") {
    Client client(kShell);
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
