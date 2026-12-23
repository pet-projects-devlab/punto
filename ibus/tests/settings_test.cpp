#include "client.hpp"

#include <catch2/catch_test_macros.hpp>

#include <gio/gio.h>

#include <csignal>
#include <initializer_list>
#include <string>
#include <vector>

using namespace punto::ibus::test;
using namespace std::chrono_literals;

namespace {

const std::string kShell = "gnome-shell";

// Settings that get their former values back at the end.
class TestSettings {
public:
    explicit TestSettings(const char* schema) : settings_(g_settings_new(schema)) {}
    ~TestSettings() {
        for (const auto& key : changed_) {
            g_settings_reset(settings_, key.c_str());
        }
        apply();
        g_object_unref(settings_);
    }
    TestSettings(const TestSettings&) = delete;
    TestSettings& operator=(const TestSettings&) = delete;

    void set(const char* key, std::initializer_list<const char*> values) {
        std::vector<const char*> list(values);
        list.push_back(nullptr);
        changed_.emplace_back(key);
        g_settings_set_strv(settings_, key, list.data());
        apply();
    }
    void set(const char* key, const char* value) {
        changed_.emplace_back(key);
        g_settings_set_string(settings_, key, value);
        apply();
    }

private:
    static void apply() {
        g_settings_sync();
        run_for(300ms);  // the program watches the file of the settings
    }

    GSettings* settings_;
    std::vector<std::string> changed_;
};

}  // namespace

TEST_CASE("Changed hotkey applies at once") {
    Client client("gtk3-im:app");  // needs no extension
    client.focus_in();
    REQUIRE(activate("punto-us"));
    client.type("a ");  // the program runs
    TestSettings settings("org.punto.ibus");
    settings.set("convert-word", {"NoSuchKey", "<Control>F12", "<Shift>F11", "F12"});
    client.type("ghbdtn");
    CHECK(client.tap(IBUS_KEY_Pause));
    client.type("ghbdtn");
    CHECK(client.tap(IBUS_KEY_F12, IBUS_CONTROL_MASK));
    client.type("ghbdtn");
    CHECK_FALSE(client.tap(IBUS_KEY_F12));
    CHECK(run_until([&] { return client.text == "a ghbdtnghbdtnпривет"; }));
    client.type(" ghbdtn");
    CHECK_FALSE(client.tap(IBUS_KEY_F11, IBUS_SHIFT_MASK));
    CHECK(run_until([&] { return client.text == "a ghbdtnghbdtnпривет привет"; }));
}

TEST_CASE("Excluded program gets all keys") {
    TestSettings settings("org.punto.ibus");
    settings.set("excluded-programs", {"org.mozilla.Firefox"});
    Client client(kShell);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    Caller extension;
    REQUIRE(extension.call("Attach").empty());
    REQUIRE(extension.call("SetProgram", "firefox").empty());
    CHECK(client.type("ghbdtn"));
    CHECK(client.tap(IBUS_KEY_Pause));
    CHECK(client.tap(IBUS_KEY_Pause, IBUS_SHIFT_MASK));

    settings.set("excluded-programs", {});
    CHECK(client.type(" ghbdtn"));
    CHECK(client.hotkey());
    CHECK(run_until([&] { return client.text == "ghbdtn привет"; }));
}

#ifdef PUNTO_RUSSIAN_LOCALE

namespace {

// The engine program with LC_NUMERIC set to `numeric`, instead of the one ibus-daemon started.
class Program {
public:
    explicit Program(const char* numeric) {
        stop();
        gchar** environment = g_get_environ();
        if (numeric != nullptr) {
            environment = g_environ_setenv(environment, "LC_NUMERIC", numeric, TRUE);
        }
        std::string program = PUNTO_IBUS_PROGRAM;
        std::string option = "--ibus";
        gchar* arguments[] = {program.data(), option.data(), nullptr};
        GPid started = 0;
        REQUIRE(g_spawn_async(nullptr, arguments, environment, G_SPAWN_DEFAULT, nullptr, nullptr, &started, nullptr));
        g_strfreev(environment);
        REQUIRE(run_until([&] { return caller_.engine_process() == started; }));
    }
    ~Program() { stop(); }
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

private:
    void stop() {
        if (const auto process = caller_.engine_process(); process != 0) {
            kill(process, SIGTERM);
            run_until([&] { return caller_.engine_process() == 0; });
        }
    }

    Caller caller_;
};

// What Ctrl+Shift+Pause makes of the selected `number`.
std::string in_words(const std::string& number) {
    Client client(kShell);
    client.focus_in();
    REQUIRE(activate("punto-us"));
    client.type(number);
    client.select(number.size());
    client.tap(IBUS_KEY_Pause, IBUS_CONTROL_MASK | IBUS_SHIFT_MASK);
    run_for(50ms);
    return client.text;
}

}  // namespace

TEST_CASE("Region of GNOME sets the separator") {
    const std::string words = "Two hundred forty-seven dollars 23 cents";
    // ibus-daemon knows the engines only after their program ran once.
    {
        Client client(kShell);
        client.focus_in();
        REQUIRE(activate("punto-us"));
    }
    TestSettings settings("org.gnome.system.locale");
    {
        Program program(nullptr);
        settings.set("region", "ru_RU.UTF-8");
        CHECK(in_words("$247,23") == words);
        CHECK(in_words("$247.23") == "$247.23");
        settings.set("region", "xx_XX.UTF-8");
        CHECK(in_words("$247,23") == "$247,23");
        CHECK(in_words("$247.23") == words);
    }
    settings.set("region", "");
    Program program("ru_RU.UTF-8");
    CHECK(in_words("$247,23") == words);
    CHECK(in_words("$247.23") == "$247.23");
}

#endif
