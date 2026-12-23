// In-process tests of the Punto addon: a real Fcitx5 Instance with the test frontend, the test UI, the
// test input method `puntotestim` and the addon under test. ctest runs every
// test case in its own process, so each process creates one Instance.

#include <catch2/catch_test_macros.hpp>

#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/event.h>
#include <fcitx-utils/eventdispatcher.h>
#include <fcitx-utils/key.h>
#include <fcitx-utils/testing.h>
#include <fcitx-utils/utf8.h>
#include <fcitx/addoninfo.h>
#include <fcitx/addonmanager.h>
#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputmethodgroup.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx/instance.h>
#include <clipboard_public.h>
#include <testfrontend_public.h>
#if __has_include(<fcitx-utils/standardpaths.h>)
#include <fcitx-utils/standardpaths.h>
#else
#include <fcitx-utils/standardpath.h>
#endif

#include <algorithm>
#include <clocale>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <dlfcn.h>
#include <libintl.h>

// The translations are not installed when the tests run, so the directory the addon registers for its
// domain is replaced by the one of the build tree. The linker makes Fcitx5 call this definition instead of
// the one of the C library.
extern "C" char* bindtextdomain(const char* domain, const char* dir) noexcept {
    static const auto original =
        reinterpret_cast<char* (*)(const char*, const char*)>(dlsym(RTLD_NEXT, "bindtextdomain"));
    if (dir != nullptr && std::string_view(domain) == "fcitx5-punto") {
        dir = PUNTO_TEST_TRANSLATION_DIR;
    }
    return original(domain, dir);
}

namespace {

// A key as a real frontend sends it: keysym plus the X11 keycode (evdev code + 8). Fcitx5 translates
// keys through the layout of the active input method by keycode, so a key without one becomes NoSymbol
// as soon as `keyboard-ru` is active.
fcitx::Key key_with_code(fcitx::KeySym sym) {
    static const std::string letters = "qwertyuiopasdfghjklzxcvbnm";
    static const int codes[] = {24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 38, 39, 40,
                                41, 42, 43, 44, 45, 46, 52, 53, 54, 55, 56, 57, 58};
    int code = 0;
    if (sym == FcitxKey_Pause || sym == FcitxKey_Break) {
        code = 127;
    } else if (sym == FcitxKey_Left) {
        code = 113;
    } else if (sym == FcitxKey_Shift_L) {
        code = 50;
    } else if (sym == FcitxKey_Control_L) {
        code = 37;
    } else if (sym == FcitxKey_Alt_L) {
        code = 64;
    } else if (sym == FcitxKey_F12) {
        code = 96;
    } else if (const auto pos = letters.find(static_cast<char>(sym)); pos != std::string::npos) {
        code = codes[pos];
    }
    return fcitx::Key(sym, fcitx::KeyStates(), code);
}

// The key `sym` pressed while the modifier key `modifier` is held.
fcitx::Key with_modifier(fcitx::KeySym modifier, fcitx::KeySym sym) {
    const auto key = key_with_code(sym);
    return fcitx::Key(sym, fcitx::Key::keySymToStates(modifier), key.code());
}

// The program name of the field every scenario starts with.
constexpr const char* kProgram = "punto-test-app";

// One focused input field of the test frontend inside a running Instance.
class Field {
public:
    explicit Field(fcitx::Instance& instance, const std::string& program = kProgram)
        : instance_(instance), frontend_(*instance.addonManager().addon("testfrontend")) {
        uuid_ = frontend_.call<fcitx::ITestFrontend::createInputContext>(program);
        ic_ = instance_.inputContextManager().findByUUID(uuid_);
        ic_->focusIn();
        forwardWatcher_ = instance_.watchEvent(
            fcitx::EventType::InputContextForwardKey, fcitx::EventWatcherPhase::Default,
            [this](fcitx::Event& event) {
                auto& forward = static_cast<fcitx::ForwardKeyEvent&>(event);
                const auto sym = forward.rawKey().sym();
                if (!forward.isRelease()) {
                    events.push_back("forward " + fcitx::Key::keySymToString(sym));
                    lastForwardUs = fcitx::now(CLOCK_MONOTONIC);
                } else if (sym != FcitxKey_BackSpace) {
                    events.push_back("forward release " + fcitx::Key::keySymToString(sym));
                }
            });
        commitWatcher_ = instance_.watchEvent(
            fcitx::EventType::InputContextCommitString, fcitx::EventWatcherPhase::Default,
            [this](fcitx::Event& event) {
                events.push_back("commit " + static_cast<fcitx::CommitStringEvent&>(event).text());
                lastCommitUs = fcitx::now(CLOCK_MONOTONIC);
            });
    }

    // Presses and releases `key` the way the XIM and DBus frontends do: events to the application are
    // blocked while the key is processed and delivered right after it. A press
    // nobody consumed reaches the application after those events and is recorded as `key <name>`.
    // Returns whether the press was consumed.
    bool press(const fcitx::Key& key) {
        const bool consumed = pressOnly(key);
        send(key, true);
        return consumed;
    }

    // Presses `key` without releasing it, as a held key does.
    bool pressOnly(const fcitx::Key& key) {
        const bool consumed = send(key, false);
        if (!consumed) {
            events.push_back("key " + fcitx::Key::keySymToString(key.sym()));
        }
        return consumed;
    }

    // Presses the modifier key `modifier` while `others` are held and keeps it held; not recorded in `events`.
    void hold(fcitx::KeySym modifier, fcitx::KeyStates others = fcitx::KeyStates()) {
        send(fcitx::Key(modifier, others, key_with_code(modifier).code()), false);
    }

    // Releases `key`; not recorded in `events`.
    void releaseKey(const fcitx::Key& key) { send(key, true); }

    // Releases the modifier key `modifier` while `others` stay held; as in a real session, its own state is
    // still set.
    void release(fcitx::KeySym modifier, fcitx::KeyStates others = fcitx::KeyStates()) {
        const auto key = key_with_code(modifier);
        send(fcitx::Key(modifier, fcitx::Key::keySymToStates(modifier) | others, key.code()), true);
    }

    // Presses `sym` with the modifier key `modifier` held around it.
    bool pressWith(fcitx::KeySym modifier, fcitx::KeySym sym) {
        hold(modifier);
        const bool consumed = press(with_modifier(modifier, sym));
        release(modifier);
        return consumed;
    }

    // Presses the number to words hotkey: `sym` with Ctrl and Shift held around it.
    bool pressNumberHotkey(fcitx::KeySym sym = FcitxKey_Pause) {
        hold(FcitxKey_Control_L);
        hold(FcitxKey_Shift_L);
        const bool consumed = press(fcitx::Key(sym, fcitx::KeyState::Ctrl_Shift, key_with_code(sym).code()));
        release(FcitxKey_Shift_L, fcitx::KeyState::Ctrl);
        release(FcitxKey_Control_L);
        return consumed;
    }

    // The field reports `text` with every character between `anchor` and `cursor` selected.
    void report(const std::string& text, unsigned int anchor, unsigned int cursor) {
        ic_->setCapabilityFlags(ic_->capabilityFlags() | fcitx::CapabilityFlag::SurroundingText);
        ic_->surroundingText().setText(text, cursor, anchor);
        ic_->updateSurroundingText();
    }

    // The field reports the text `selected`, all of it selected.
    void reportSelected(const std::string& selected) {
        report(selected, 0, static_cast<unsigned int>(fcitx::utf8::length(selected)));
    }

    // The field reports text with nothing selected.
    void reportNothingSelected() { report("text", 4, 4); }

    // The primary selection stored in the clipboard module.
    void setPrimary(const std::string& text) {
        instance_.addonManager().addon("clipboard")->call<fcitx::IClipboard::setPrimary>("", text);
    }
    std::string primary() {
        return instance_.addonManager().addon("clipboard")->call<fcitx::IClipboard::primary>(ic_);
    }

    // Presses the keys of `ascii` (Latin keysyms equal their ASCII codes).
    void type(std::string_view ascii) {
        for (const char c : ascii) {
            press(key_with_code(static_cast<fcitx::KeySym>(c)));
        }
    }

    // The input method the user chooses from the menu.
    void switchTo(const std::string& im) { instance_.setCurrentInputMethod(ic_, im, false); }

    std::string im() { return instance_.inputMethod(ic_); }

    fcitx::InputContext& ic() { return *ic_; }

    // Whether events to the application are blocked while a key is processed, as the XIM and DBus
    // frontends do (default); false delivers them at once.
    bool lateDelivery = true;

    // Forwarded key presses, committed texts and keys that reached the application, in order.
    std::vector<std::string> events;

    // When the last key was forwarded and the last text was committed.
    std::uint64_t lastForwardUs = 0;
    std::uint64_t lastCommitUs = 0;

private:
    // Sends one key event; returns whether it was consumed.
    bool send(const fcitx::Key& key, bool isRelease) {
        std::optional<fcitx::InputContextEventBlocker> blocker;
        if (lateDelivery) {
            blocker.emplace(ic_);
        }
        return frontend_.call<fcitx::ITestFrontend::sendKeyEvent>(uuid_, key, isRelease);
    }

    fcitx::Instance& instance_;
    fcitx::AddonInstance& frontend_;
    fcitx::ICUUID uuid_{};
    fcitx::InputContext* ic_ = nullptr;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> forwardWatcher_;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> commitWatcher_;
};

using Step = std::function<void(fcitx::Instance&, Field&)>;

// Time between scenario steps: longer than the addon's 30 ms commit delay, so a delayed commit has
// happened when the next step starts.
constexpr std::uint64_t kStepGapUs = 100'000;

#if __has_include(<fcitx-utils/standardpaths.h>)
using FcitxPaths = fcitx::StandardPaths;
#else
using FcitxPaths = fcitx::StandardPath;
#endif

// A test environment whose user configuration directory holds only `conf/punto.conf`. It replaces
// setupTestingEnvironment(), after which newer Fcitx5 finds no saved configuration at all.
class SavedConfig {
public:
    explicit SavedConfig(const std::string& puntoConf) {
        auto path = (std::filesystem::temp_directory_path() / "punto-test-XXXXXX").string();
        REQUIRE(mkdtemp(path.data()) != nullptr);
        dir_ = path;
        std::filesystem::create_directory(dir_ / "conf");
        std::ofstream(dir_ / "conf" / "punto.conf") << puntoConf;
        const std::filesystem::path addonDir(FcitxPaths::fcitxPath("addondir"));
        const std::filesystem::path testingDir(FcitxPaths::fcitxPath("pkgdatadir", "testing"));
        setenv("SKIP_FCITX_PATH", "1", 1);
        setenv("FCITX_CONFIG_HOME", dir_.c_str(), 1);
        setenv("FCITX_DATA_HOME", dir_.c_str(), 1);
        setenv("FCITX_ADDON_DIRS", (PUNTO_ADDON_DIR ":" PUNTO_TESTIM_DIR ":" + addonDir.string()).c_str(), 1);
        setenv("FCITX_DATA_DIRS", (PUNTO_TEST_DATA_DIR ":" + testingDir.string()).c_str(), 1);
    }
    ~SavedConfig() {
        std::error_code ignored;
        std::filesystem::remove_all(dir_, ignored);
    }
    SavedConfig(const SavedConfig&) = delete;
    SavedConfig& operator=(const SavedConfig&) = delete;

private:
    std::filesystem::path dir_;
};

// Starts an Instance with the addon, sets the group to `keyboard-us`, `keyboard-ru`,
// `punto-test-other`, creates a focused field and runs `steps` one after another inside the event
// loop, kStepGapUs apart. `savedText` is the text of the saved
// `conf/punto.conf` that Fcitx5 finds when it starts; without `clipboard` the clipboard module is not
// loaded.
void run(const std::vector<Step>& steps, const std::optional<std::string>& savedText = std::nullopt,
         bool clipboard = true) {
    std::optional<SavedConfig> configDir;
    if (savedText) {
        configDir.emplace(*savedText);
    } else {
        fcitx::setupTestingEnvironment("/", {PUNTO_ADDON_DIR, PUNTO_TESTIM_DIR}, {PUNTO_TEST_DATA_DIR});
    }
    char arg0[] = "punto_fcitx5_tests";
    char arg1[] = "--disable=all";
    std::string arg2 = "--enable=testfrontend,testui,puntotestim,punto";
    if (clipboard) {
        arg2 += ",clipboard";
    }
    char* argv[] = {arg0, arg1, arg2.data()};
    fcitx::Instance instance(3, argv);
    instance.addonManager().registerDefaultLoader(nullptr);
    fcitx::EventDispatcher dispatcher;
    dispatcher.attach(&instance.eventLoop());
    std::unique_ptr<Field> field;
    std::unique_ptr<fcitx::EventSourceTime> timer;
    std::size_t next = 0;
    dispatcher.schedule([&] {
        auto group = instance.inputMethodManager().currentGroup();
        group.inputMethodList().clear();
        for (const char* name : {"keyboard-us", "keyboard-ru", "punto-test-other"}) {
            group.inputMethodList().emplace_back(name);
        }
        group.setDefaultInputMethod("");
        instance.inputMethodManager().setGroup(std::move(group));
        field = std::make_unique<Field>(instance);
        timer = instance.eventLoop().addTimeEvent(
            CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC), 1000,  // 1 ms; 0 means the sd-event default of 250 ms
            [&](fcitx::EventSourceTime* source, std::uint64_t) {
                if (next < steps.size()) {
                    steps[next++](instance, *field);
                    source->setNextInterval(kStepGapUs);
                    source->setOneShot();
                } else {
                    field.reset();
                    instance.exit();
                }
                return true;
            });
    });
    instance.exec();
}

const fcitx::Key kPause = key_with_code(FcitxKey_Pause);

// What the application gets when a selection hotkey is pressed with Alt.
const std::vector<std::string> kControlTap{"forward Control_L", "forward release Control_L"};

std::vector<std::string> backspaces_then(std::size_t count, const std::string& commit) {
    std::vector<std::string> events(count, "forward BackSpace");
    events.push_back("commit " + commit);
    return events;
}

// Converts the selection `text`, after which nothing is selected, and starts recording events anew.
void convert_selection(Field& field, const std::string& text) {
    field.reportSelected(text);
    field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
    field.reportNothingSelected();
    field.events.clear();
}

// Changes one option of the addon.
void set_option(fcitx::Instance& instance, const std::string& path, const std::string& value) {
    fcitx::RawConfig config;
    config.setValueByPath(path, value);
    instance.addonManager().addon("punto")->setConfig(config);
}

// Changes only the option `Enabled`, as the tray does.
void set_enabled(fcitx::Instance& instance, bool on) {
    set_option(instance, "Enabled", on ? "True" : "False");
}

// `key` as the keyboard repeats it while it is held down.
fcitx::Key repeated(const fcitx::Key& key) {
    return fcitx::Key(key.sym(), key.states() | fcitx::KeyState::Repeat, key.code());
}

// Makes `program` the only excluded program; an empty name empties the list.
void set_excluded(fcitx::Instance& instance, const std::string& program) {
    set_option(instance, program.empty() ? "ExcludedPrograms" : "ExcludedPrograms/0", program);
}

// The last used program as the addon reports it, e.g. `kate True`; a missing report reads as empty values.
std::string last_program(fcitx::Instance& instance) {
    fcitx::RawConfig config;
    if (const auto* report = instance.addonManager().addon("punto")->getSubConfig("program")) {
        report->save(config);
    }
    const auto* name = config.valueByPath("Name");
    const auto* excluded = config.valueByPath("Excluded");
    return (name != nullptr ? *name : "") + " " + (excluded != nullptr ? *excluded : "");
}

// Asks the addon to change the list, as the tray does; an empty argument is left out of the request.
void request_exclusion(fcitx::Instance& instance, const std::string& name, const std::string& excluded) {
    fcitx::RawConfig config;
    if (!name.empty()) {
        config.setValueByPath("Name", name);
    }
    if (!excluded.empty()) {
        config.setValueByPath("Excluded", excluded);
    }
    instance.addonManager().addon("punto")->setSubConfig("program", config);
}

// The option `ExcludedPrograms` as Fcitx5 reports it.
std::vector<std::string> excluded_programs(fcitx::Instance& instance) {
    fcitx::RawConfig config;
    instance.addonManager().addon("punto")->getConfig()->save(config);
    std::vector<std::string> programs;
    if (const auto list = config.get("ExcludedPrograms")) {
        for (const auto& index : list->subItems()) {
            programs.push_back(list->get(index)->value());
        }
    }
    return programs;
}

// The text of the saved `conf/punto.conf`.
std::string saved_conf() {
    std::ifstream file(std::filesystem::path(std::getenv("FCITX_CONFIG_HOME")) / "conf" / "punto.conf");
    return {std::istreambuf_iterator<char>(file), {}};
}

// The default keys of every hotkey option except `ConvertKeys`, also of options added later.
std::vector<fcitx::Key> selection_hotkeys(fcitx::Instance& instance) {
    fcitx::RawConfig config;
    instance.addonManager().addon("punto")->getConfig()->save(config);
    std::vector<fcitx::Key> keys;
    for (const auto& option : config.subItems()) {
        if (!option.ends_with("Keys") || option == "ConvertKeys") {
            continue;
        }
        const auto list = config.get(option);
        for (const auto& index : list->subItems()) {
            const fcitx::Key key(list->get(index)->value());
            keys.emplace_back(key.sym(), key.states(), kPause.code());
        }
    }
    return keys;
}

// The option `Enabled` as Fcitx5 reports it; empty when the addon has no such option.
std::string enabled_option(fcitx::Instance& instance) {
    fcitx::RawConfig config;
    instance.addonManager().addon("punto")->getConfig()->save(config);
    const auto* value = config.valueByPath("Enabled");
    return value != nullptr ? *value : "";
}

// Name and label of an option.
using Labels = std::vector<std::pair<std::string, std::string>>;

// The labels of all options in the settings, as Fcitx5 passes them to the settings program.
Labels option_labels(fcitx::Instance& instance) {
    fcitx::RawConfig description;
    instance.addonManager().addon("punto")->getConfig()->dumpDescription(description);
    Labels labels;
    const auto options = description.get("PuntoConfig");
    REQUIRE(options != nullptr);
    for (const auto& option : options->subItems()) {
        const auto* label = options->valueByPath(option + "/Description");
        labels.emplace_back(option, label != nullptr ? *label : "");
    }
    return labels;
}

// Whether `text` has a letter outside ASCII, as every Russian text has.
bool is_russian(const std::string& text) {
    return std::ranges::any_of(text, [](char c) { return static_cast<unsigned char>(c) >= 0x80; });
}

}  // namespace

TEST_CASE("Pause converts the typed word") {
    std::string startIm;
    bool consumed = false;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             startIm = field.im();
             field.type("ghbdtn");
             field.events.clear();
             consumed = field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(startIm == "keyboard-us");
    CHECK(consumed);
    CHECK(events == backspaces_then(6, "привет"));
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Pause again restores the word") {
    bool consumed = false;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             field.lateDelivery = false;
             field.type("ghbdtn");
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             field.events.clear();
             consumed = field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(consumed);
    CHECK(events == backspaces_then(6, "ghbdtn"));
    CHECK(im == "keyboard-us");
}

TEST_CASE("Pause with nothing typed switches the layout") {
    std::string startIm;
    bool consumed = false;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             startIm = field.im();
             field.events.clear();
             consumed = field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(startIm == "keyboard-us");
    CHECK(consumed);
    CHECK(events.empty());
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Pause in another input method does nothing") {
    std::string startIm;
    bool consumed = false;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             field.switchTo("punto-test-other");
             startIm = field.im();
             field.type("ghbdtn");
             field.events.clear();
             consumed = field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(startIm == "punto-test-other");
    CHECK(consumed);
    CHECK(events.empty());
    CHECK(im == "punto-test-other");
}

TEST_CASE("Focus change forgets the word") {
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             field.type("ghbdtn");
             field.ic().focusOut();
             field.ic().focusIn();
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(events.empty());
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Manual layout switch forgets the word") {
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             field.type("ghbdtn");
             field.switchTo("keyboard-ru");
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(events.empty());
    CHECK(im == "keyboard-us");
}

TEST_CASE("Text committed by the input method is tracked") {
    std::vector<std::string> typed;
    std::vector<std::string> events;
    run({[&](fcitx::Instance&, Field& field) {
             field.type("x");  // the test input method consumes `x` and commits `gh`
             typed = field.events;
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(typed == std::vector<std::string>{"commit gh"});
    CHECK(events == backspaces_then(2, "пр"));
}

TEST_CASE("Changed hotkey converts") {
    bool f12Consumed = false;
    std::vector<std::string> events;
    bool pauseConsumed = true;
    run({[&](fcitx::Instance& instance, Field& field) {
             fcitx::RawConfig config;
             config.setValueByPath("ConvertKeys/0", "F12");
             instance.addonManager().addon("punto")->setConfig(config);
             field.type("ghbdtn");
             field.events.clear();
             f12Consumed = field.press(key_with_code(FcitxKey_F12));
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             pauseConsumed = field.press(kPause);
         }});
    CHECK(f12Consumed);
    CHECK(events == backspaces_then(6, "привет"));
    CHECK_FALSE(pauseConsumed);
}

TEST_CASE("Pause again restores the word when events are delivered late") {
    std::vector<std::string> events;
    std::string im;
    std::vector<std::string> third;
    run({[&](fcitx::Instance&, Field& field) {
             // Both presses in one step: the first commit is still pending at the second Pause, which
             // commits it while the frontend blocks events, so that own commit arrives late.
             field.type("ghbdtn");
             field.press(kPause);
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
             // A late own commit tracked as typed text would show up in the next conversion.
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) { third = field.events; }});
    auto expected = std::vector<std::string>{"commit привет"};
    const auto second = backspaces_then(6, "ghbdtn");
    expected.insert(expected.end(), second.begin(), second.end());
    CHECK(events == expected);
    CHECK(im == "keyboard-us");
    CHECK(third == backspaces_then(6, "привет"));
}

TEST_CASE("Key pressed before the delayed commit") {
    std::vector<std::string> afterPause;
    std::vector<std::string> afterKey;
    run({[&](fcitx::Instance&, Field& field) {
        field.type("ghbdtn");
        field.events.clear();
        field.press(kPause);
        afterPause = field.events;
        field.press(key_with_code(FcitxKey_a));
        afterKey = field.events;
    }});
    CHECK(afterPause == std::vector<std::string>(6, "forward BackSpace"));
    // `keyboard-ru` is active after Pause: Fcitx5 translates the key `a` and commits `ф` for it.
    auto expected = backspaces_then(6, "привет");
    expected.push_back("commit ф");
    CHECK(afterKey == expected);
}

TEST_CASE("Focus change before the delayed commit") {
    std::vector<std::string> atFocusOut;
    std::vector<std::string> afterDelay;
    run({[&](fcitx::Instance&, Field& field) {
             field.type("ghbdtn");
             field.events.clear();
             field.press(kPause);
             field.ic().focusOut();
             atFocusOut = field.events;
         },
         [&](fcitx::Instance&, Field& field) { afterDelay = field.events; }});
    CHECK(atFocusOut == backspaces_then(6, "привет"));
    CHECK(afterDelay == atFocusOut);
}

TEST_CASE("Word typed in the Russian layout converts") {
    std::vector<std::string> typed;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             field.switchTo("keyboard-ru");
             field.events.clear();
             field.type("ghbdtn");  // Fcitx5 commits the translated characters of `keyboard-ru`
             typed = field.events;
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    // Precondition of the scenario, not addon behavior: Fcitx5 commits the translated characters itself.
    CHECK(typed == std::vector<std::string>{"commit п", "commit р", "commit и", "commit в", "commit е",
                                            "commit т"});
    CHECK(events == backspaces_then(6, "ghbdtn"));
    CHECK(im == "keyboard-us");
}

TEST_CASE("Punto is on by default") {
    std::string option;
    std::vector<std::string> events;
    run({[&](fcitx::Instance& instance, Field& field) {
             option = enabled_option(instance);
             field.type("ghbdtn");
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(option == "True");
    CHECK(events == backspaces_then(6, "привет"));
}

TEST_CASE("Hotkey reaches the application when off") {
    bool consumed = true;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance& instance, Field& field) {
             set_enabled(instance, false);
             field.type("ghbdtn");
             field.events.clear();
             consumed = field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK_FALSE(consumed);
    CHECK(events == std::vector<std::string>{"key Pause"});
    CHECK(im == "keyboard-us");
}

TEST_CASE("Text typed while off is not converted") {
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance& instance, Field& field) {
             set_enabled(instance, false);
             field.type("ghbdtnx");  // the last key is a commit of the test input method
             set_enabled(instance, true);
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(events.empty());
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Word typed before turning off is forgotten") {
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance& instance, Field& field) {
             field.type("ghbdtn");
             set_enabled(instance, false);
             set_enabled(instance, true);
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(events.empty());
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Turning off finishes a started conversion") {
    std::vector<std::string> atTurningOff;
    std::vector<std::string> afterDelay;
    run({[&](fcitx::Instance& instance, Field& field) {
             field.type("ghbdtn");
             field.events.clear();
             field.press(kPause);
             set_enabled(instance, false);
             atTurningOff = field.events;
         },
         [&](fcitx::Instance&, Field& field) { afterDelay = field.events; }});
    CHECK(atTurningOff == backspaces_then(6, "привет"));
    CHECK(afterDelay == atTurningOff);
}

TEST_CASE("Changing only Enabled keeps the hotkeys") {
    std::vector<std::string> events;
    run({[&](fcitx::Instance& instance, Field& field) {
             fcitx::RawConfig config;
             config.setValueByPath("ConvertKeys/0", "F12");
             instance.addonManager().addon("punto")->setConfig(config);
             set_enabled(instance, false);
             set_enabled(instance, true);
             field.type("ghbdtn");
             field.events.clear();
             field.press(key_with_code(FcitxKey_F12));
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(events == backspaces_then(6, "привет"));
}

TEST_CASE("Fcitx5 starts with Punto off") {
    std::string option;
    bool consumed = true;
    std::vector<std::string> events;
    run({[&](fcitx::Instance& instance, Field& field) {
             option = enabled_option(instance);
             field.type("ghbdtn");
             field.events.clear();
             consumed = field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }},
        "Enabled=False\n");
    CHECK(option == "False");
    CHECK_FALSE(consumed);
    CHECK(events == std::vector<std::string>{"key Pause"});
}

TEST_CASE("Shift Pause converts the selection") {
    std::string startIm;
    bool consumed = false;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
        startIm = field.im();
        field.reportSelected("ghbdtn");
        consumed = field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        events = field.events;
        im = field.im();
    }});
    CHECK(startIm == "keyboard-us");
    CHECK(consumed);
    CHECK(events == std::vector<std::string>{"commit привет"});
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Alt Pause inverts the case of the selection") {
    bool consumed = false;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
        field.reportSelected("pRIVET");
        consumed = field.pressWith(FcitxKey_Alt_L, FcitxKey_Pause);
        events = field.events;
        im = field.im();
    }});
    CHECK(consumed);
    auto expected = kControlTap;
    expected.push_back("commit Privet");
    CHECK(events == expected);
    CHECK(im == "keyboard-us");
}

TEST_CASE("Ctrl Pause transliterates the selection") {
    for (const auto sym : {FcitxKey_Pause, FcitxKey_Break}) {
        bool consumed = false;
        std::vector<std::string> events;
        run({[&](fcitx::Instance&, Field& field) {
            field.reportSelected("привет");
            consumed = field.pressWith(FcitxKey_Control_L, sym);
            events = field.events;
        }});
        CHECK(consumed);
        CHECK(events == std::vector<std::string>{"commit privet"});
    }
}

TEST_CASE("Selection hotkey with nothing selected does nothing") {
    bool consumed = false;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             field.reportNothingSelected();
             consumed = field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(consumed);
    CHECK(events.empty());
    CHECK(im == "keyboard-us");
}

TEST_CASE("Changed selection hotkey works") {
    bool f12Consumed = false;
    std::vector<std::string> events;
    bool pauseConsumed = true;
    run({[&](fcitx::Instance& instance, Field& field) {
        set_option(instance, "ConvertSelectionKeys/0", "F12");
        field.reportSelected("ghbdtn");
        f12Consumed = field.press(key_with_code(FcitxKey_F12));
        events = field.events;
        pauseConsumed = field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
    }});
    CHECK(f12Consumed);
    CHECK(events == std::vector<std::string>{"commit привет"});
    CHECK_FALSE(pauseConsumed);
}

TEST_CASE("Selection hotkeys reach the application when off") {
    bool consumed = true;
    std::vector<std::string> events;
    run({[&](fcitx::Instance& instance, Field& field) {
             set_enabled(instance, false);
             field.reportSelected("ghbdtn");
             consumed = field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK_FALSE(consumed);
    CHECK(events == std::vector<std::string>{"key Pause"});
}

TEST_CASE("Selection hotkey in a password field does nothing") {
    bool consumed = false;
    std::vector<std::string> events;
    run({[&](fcitx::Instance&, Field& field) {
             field.ic().setCapabilityFlags(field.ic().capabilityFlags() | fcitx::CapabilityFlag::Password);
             field.reportSelected("ghbdtn");
             consumed = field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(consumed);
    CHECK(events.empty());
}

TEST_CASE("Long selection is committed in pieces") {
    std::vector<std::string> events;
    run({[&](fcitx::Instance&, Field& field) {
        field.reportSelected(std::string(2000, 'f'));
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        events = field.events;
    }});
    CHECK(events.size() > 1);
    std::string whole;
    for (const auto& event : events) {
        REQUIRE(event.starts_with("commit "));
        const auto piece = event.substr(std::string_view("commit ").size());
        CHECK(piece.size() <= 1900);
        CHECK(fcitx::utf8::validate(piece));
        whole += piece;
    }
    std::string expected;
    for (int i = 0; i < 2000; ++i) {
        expected += "а";
    }
    CHECK(whole == expected);
}

TEST_CASE("Last word is forgotten after a selection action") {
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             field.type("ghbdtn");
             field.reportSelected("ghbdtn");
             field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(events.empty());
    CHECK(im == "keyboard-us");
}

TEST_CASE("Addon works without the clipboard module") {
    bool loaded = true;
    std::vector<std::string> events;
    run({[&](fcitx::Instance& instance, Field& field) {
            loaded = instance.addonManager().addon("clipboard") != nullptr;
            field.reportSelected("ghbdtn");
            field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
            events = field.events;
        }},
        std::nullopt, false);
    CHECK_FALSE(loaded);
    CHECK(events == std::vector<std::string>{"commit привет"});
}

TEST_CASE("Holding the hotkey acts once") {
    std::vector<bool> consumed;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             const auto shiftPause = with_modifier(FcitxKey_Shift_L, FcitxKey_Pause);
             field.reportSelected("ghbdtn");
             field.hold(FcitxKey_Shift_L);
             consumed.push_back(field.pressOnly(shiftPause));
             field.reportNothingSelected();
             consumed.push_back(field.pressOnly(repeated(shiftPause)));
             consumed.push_back(field.pressOnly(repeated(shiftPause)));
             field.release(FcitxKey_Shift_L);
             consumed.push_back(field.press(repeated(kPause)));
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(consumed == std::vector<bool>(4, true));
    CHECK(events == std::vector<std::string>{"commit привет"});
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Selection left from the previous field is ignored") {
    std::vector<std::string> stale;
    std::vector<std::string> reported;
    std::vector<std::string> early;
    run({[&](fcitx::Instance&, Field& field) {
        field.reportSelected("ghbdtn");
        field.ic().focusOut();
        field.ic().focusIn();
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        stale = field.events;
        field.reportSelected("ghbdtn");
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        reported = field.events;
        // The new field's own text may arrive before its focus event: it differs from the old one.
        field.events.clear();
        field.ic().focusOut();
        field.reportSelected("vbh");
        field.ic().focusIn();
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        early = field.events;
    }});
    CHECK(stale.empty());
    CHECK(reported == std::vector<std::string>{"commit привет"});
    CHECK(early == std::vector<std::string>{"commit мир"});
}

TEST_CASE("Primary selection is converted") {
    std::vector<std::string> events;
    std::string left = "unknown";
    run({[&](fcitx::Instance&, Field& field) {
        field.reportNothingSelected();
        field.setPrimary("ghbdtn");
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        events = field.events;
        left = field.primary();
    }});
    CHECK(events == std::vector<std::string>{"commit привет"});
    CHECK(left.empty());
}

TEST_CASE("Typing outdates the primary selection") {
    std::vector<std::string> afterKey;
    std::vector<std::string> afterCommit;
    std::string left = "unknown";
    run({[&](fcitx::Instance&, Field& field) {
             field.reportNothingSelected();
             field.setPrimary("ghbdtn");
             field.press(key_with_code(FcitxKey_a));
             field.events.clear();
             field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
         },
         [&](fcitx::Instance&, Field& field) {
             afterKey = field.events;
             // Text committed by the input method: the selection appears after its key was seen.
             field.setPrimary("ghbdtn");
             field.ic().commitString("gh");
             left = field.primary();
             field.events.clear();
             field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
         },
         [&](fcitx::Instance&, Field& field) { afterCommit = field.events; }});
    CHECK(afterKey.empty());
    CHECK(left.empty());
    CHECK(afterCommit.empty());
}

TEST_CASE("Focus change outdates the primary selection") {
    std::vector<std::string> events;
    run({[&](fcitx::Instance&, Field& field) {
             field.setPrimary("ghbdtn");
             field.ic().focusOut();
             field.ic().focusIn();
             field.reportNothingSelected();
             field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(events.empty());
}

TEST_CASE("Copying keeps the primary selection") {
    std::vector<std::string> events;
    run({[&](fcitx::Instance&, Field& field) {
        field.reportNothingSelected();
        field.setPrimary("ghbdtn");
        field.pressWith(FcitxKey_Control_L, FcitxKey_c);
        field.events.clear();
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        events = field.events;
    }});
    CHECK(events == std::vector<std::string>{"commit привет"});
}

TEST_CASE("Same text selected again is converted again") {
    std::vector<std::string> events;
    run({[&](fcitx::Instance&, Field& field) {
        field.reportNothingSelected();
        field.setPrimary("ghbdtn");
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        field.press(key_with_code(FcitxKey_a));
        field.setPrimary("ghbdtn");
        field.events.clear();
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        events = field.events;
    }});
    CHECK(events == std::vector<std::string>{"commit привет"});
}

TEST_CASE("Stored copy is kept while off") {
    std::string afterKey;
    std::string afterCommit;
    std::string afterFocus;
    bool listed = false;
    SECTION("the option Enabled is off") {}
    SECTION("the program is listed") { listed = true; }
    run({[&](fcitx::Instance& instance, Field& field) {
        if (listed) {
            set_excluded(instance, kProgram);
        } else {
            set_enabled(instance, false);
        }
        field.setPrimary("ghbdtn");
        field.press(key_with_code(FcitxKey_a));
        afterKey = field.primary();
        field.ic().commitString("gh");
        afterCommit = field.primary();
        field.ic().focusOut();
        field.ic().focusIn();
        afterFocus = field.primary();
    }});
    CHECK(afterKey == "ghbdtn");
    CHECK(afterCommit == "ghbdtn");
    CHECK(afterFocus == "ghbdtn");
}

TEST_CASE("Undo waits for the modifier release") {
    std::vector<std::string> whileHeld;
    std::vector<std::string> atRelease;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             convert_selection(field, "ghbdtn");
             const auto shiftPause = with_modifier(FcitxKey_Shift_L, FcitxKey_Pause);
             field.hold(FcitxKey_Shift_L);
             field.pressOnly(shiftPause);
             field.pressOnly(repeated(shiftPause));
             field.press(repeated(shiftPause));
             field.press(shiftPause);  // pressed again while waiting
         },
         [&](fcitx::Instance&, Field& field) {
             whileHeld = field.events;
             field.release(FcitxKey_Shift_L);
             atRelease = field.events;
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(whileHeld.empty());
    CHECK(atRelease.empty());
    CHECK(events == backspaces_then(6, "ghbdtn"));
    CHECK(im == "keyboard-us");
}

TEST_CASE("Undo with Shift released first") {
    std::vector<std::string> events;
    std::string converted;
    std::string restored;
    const auto shiftPauseShiftUpFirst = [](Field& field) {
        field.hold(FcitxKey_Shift_L);
        field.pressOnly(with_modifier(FcitxKey_Shift_L, FcitxKey_Pause));
        field.release(FcitxKey_Shift_L);
        field.releaseKey(kPause);
    };
    run({[&](fcitx::Instance&, Field& field) {
             field.reportSelected("ghbdtn");
             shiftPauseShiftUpFirst(field);
             converted = field.im();
             field.reportNothingSelected();
             field.events.clear();
             shiftPauseShiftUpFirst(field);
         },
         [](fcitx::Instance&, Field&) {},
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             restored = field.im();
         }});
    CHECK(converted == "keyboard-ru");
    CHECK(events == backspaces_then(6, "ghbdtn"));
    CHECK(restored == "keyboard-us");
}

TEST_CASE("Undo without modifiers starts at once") {
    std::vector<std::string> atOnce;
    std::vector<std::string> events;
    run({[&](fcitx::Instance& instance, Field& field) {
             set_option(instance, "ConvertSelectionKeys/0", "F12");
             field.reportSelected("ghbdtn");
             field.press(key_with_code(FcitxKey_F12));
             field.reportNothingSelected();
             field.events.clear();
             // Held: the repeated press must not bring the text before the BackSpaces take effect.
             field.pressOnly(key_with_code(FcitxKey_F12));
             field.press(repeated(key_with_code(FcitxKey_F12)));
             atOnce = field.events;
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(atOnce == std::vector<std::string>(6, "forward BackSpace"));
    CHECK(events == backspaces_then(6, "ghbdtn"));
}

TEST_CASE("Undo before the application reports again") {
    std::vector<std::string> events;
    run({[&](fcitx::Instance&, Field& field) {
             field.reportSelected("ghbdtn");
             field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
             field.events.clear();
             field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(events == backspaces_then(6, "ghbdtn"));
}

// The core tests prove the rules; this one proves that the events of Fcitx5 reach them.
TEST_CASE("Events that end the undo") {
    const std::vector<std::pair<const char*, Step>> cases{
        {"key press", [](fcitx::Instance&, Field& field) { field.press(key_with_code(FcitxKey_a)); }},
        {"committed text", [](fcitx::Instance&, Field& field) { field.ic().commitString("gh"); }},
        {"field reset", [](fcitx::Instance&, Field& field) { field.ic().reset(); }},
        {"manual layout switch", [](fcitx::Instance&, Field& field) { field.switchTo("keyboard-us"); }},
        {"plain Pause", [](fcitx::Instance&, Field& field) { field.press(kPause); }},
        {"changed settings", [](fcitx::Instance& instance, Field&) { set_enabled(instance, true); }},
        {"focus change",
         [](fcitx::Instance&, Field& field) {
             field.ic().focusOut();
             field.ic().focusIn();
             field.reportNothingSelected();
         }},
    };
    for (const auto& [name, act] : cases) {
        std::vector<std::string> events;
        run({[&](fcitx::Instance& instance, Field& field) {
                 convert_selection(field, "ghbdtn");
                 act(instance, field);
                 field.events.clear();
                 field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
             },
             [&](fcitx::Instance&, Field& field) { events = field.events; }});
        CAPTURE(name);
        CHECK(events.empty());
    }
}

TEST_CASE("Focus change forgets that the field reported a selection") {
    std::vector<std::string> events;
    run({[&](fcitx::Instance&, Field& field) {
        field.reportSelected("ghbdtn");
        field.ic().focusOut();
        field.ic().focusIn();
        field.reportNothingSelected();
        field.setPrimary("ghbdtn");
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        events = field.events;
    }});
    CHECK(events == std::vector<std::string>{"commit привет"});
}

TEST_CASE("Key press cancels a waiting undo") {
    struct Case {
        const char* name;
        Step cancel;
        std::vector<std::string> expected;
    };
    const std::vector<Case> cases{
        {"key press", [](fcitx::Instance&, Field& field) { field.press(key_with_code(FcitxKey_Left)); }, {"key Left"}},
        {"field reset", [](fcitx::Instance&, Field& field) { field.ic().reset(); }, {}},
        {"turning off", [](fcitx::Instance& instance, Field&) { set_enabled(instance, false); }, {}},
    };
    for (const auto& [name, cancel, expected] : cases) {
        std::vector<std::string> beforeRelease;
        std::vector<std::string> beforeTimer;
        run({[&](fcitx::Instance&, Field& field) {
                 convert_selection(field, "ghbdtn");
                 field.hold(FcitxKey_Shift_L);
                 field.press(with_modifier(FcitxKey_Shift_L, FcitxKey_Pause));
             },
             cancel, [&](fcitx::Instance&, Field& field) { field.release(FcitxKey_Shift_L); },
             [&](fcitx::Instance& instance, Field& field) {
                 beforeRelease = field.events;
                 // The same within the 30 ms after the release.
                 set_enabled(instance, true);
                 convert_selection(field, "ghbdtn");
                 field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
                 cancel(instance, field);
             },
             [&](fcitx::Instance&, Field& field) { beforeTimer = field.events; }});
        CAPTURE(name);
        CHECK(beforeRelease == expected);
        CHECK(beforeTimer == expected);
    }
}

TEST_CASE("Key of both hotkeys cancels a waiting undo") {
    std::vector<std::string> events;
    std::string before;
    std::string im;
    run({[&](fcitx::Instance& instance, Field& field) {
             fcitx::RawConfig config;
             config.setValueByPath("ConvertKeys/0", "Shift+F12");
             config.setValueByPath("ConvertSelectionKeys/0", "Shift+Pause");
             config.setValueByPath("ConvertSelectionKeys/1", "Shift+F12");
             instance.addonManager().addon("punto")->setConfig(config);
             convert_selection(field, "ghbdtn");
             before = field.im();
             field.hold(FcitxKey_Shift_L);
             field.press(with_modifier(FcitxKey_Shift_L, FcitxKey_Pause));
             field.press(with_modifier(FcitxKey_Shift_L, FcitxKey_F12));
             field.release(FcitxKey_Shift_L);
         },
         [](fcitx::Instance&, Field&) {},
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(before == "keyboard-ru");
    CHECK(events.empty());
    CHECK(im == "keyboard-us");
}

TEST_CASE("Focus change cancels a waiting undo") {
    std::vector<std::string> events;
    run({[&](fcitx::Instance&, Field& field) {
             convert_selection(field, "ghbdtn");
             field.hold(FcitxKey_Shift_L);
             field.press(with_modifier(FcitxKey_Shift_L, FcitxKey_Pause));
             field.ic().focusOut();
             field.release(FcitxKey_Shift_L);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(events.empty());
}

TEST_CASE("Long undo gives the application more time") {
    const std::string original(200, 'f');
    std::vector<std::string> events;
    std::uint64_t delayUs = 0;
    const Step wait = [](fcitx::Instance&, Field&) {};
    run({[&](fcitx::Instance&, Field& field) {
             convert_selection(field, original);
             field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
         },
         wait, wait, wait,
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             delayUs = field.lastCommitUs - field.lastForwardUs;
         }});
    CHECK(events == backspaces_then(200, original));
    CHECK(delayUs >= 230'000);
}

TEST_CASE("Control tap is forwarded with Alt") {
    std::vector<std::string> nothingSelected;
    std::vector<std::string> undo;
    run({[&](fcitx::Instance&, Field& field) {
             field.reportNothingSelected();
             field.pressWith(FcitxKey_Alt_L, FcitxKey_Pause);
         },
         [&](fcitx::Instance&, Field& field) {
             nothingSelected = field.events;
             field.reportSelected("pRIVET");
             field.pressWith(FcitxKey_Alt_L, FcitxKey_Pause);
             field.reportNothingSelected();
             field.events.clear();
             field.pressWith(FcitxKey_Alt_L, FcitxKey_Pause);
         },
         [&](fcitx::Instance&, Field& field) { undo = field.events; }});
    CHECK(nothingSelected == kControlTap);
    // The tap does not cancel the undo that waits for the release of Alt.
    auto expected = kControlTap;
    const auto restored = backspaces_then(6, "pRIVET");
    expected.insert(expected.end(), restored.begin(), restored.end());
    CHECK(undo == expected);
}

TEST_CASE("No Control tap without Alt") {
    std::vector<std::string> events;
    run({[&](fcitx::Instance& instance, Field& field) {
             field.reportNothingSelected();
             field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
             field.pressWith(FcitxKey_Control_L, FcitxKey_Pause);
             // Ctrl held together with Alt already keeps the menu closed.
             set_option(instance, "InvertCaseKeys/0", "Control+Alt+Pause");
             field.press(fcitx::Key(FcitxKey_Pause, fcitx::KeyState::Ctrl_Alt, 127));
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(events.empty());
}

TEST_CASE("Late text of the previous field does not hide a terminal") {
    std::vector<std::string> late;
    std::vector<std::string> fromTerminal;
    std::vector<std::string> sameText;
    run({[&](fcitx::Instance&, Field& field) {
        field.report("end", 3, 3);
        field.ic().focusOut();
        field.ic().focusIn();
        field.report("end", 3, 3);
        field.report("", 0, 0);
        field.setPrimary("ghbdtn");
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        late = field.events;

        // From a terminal to a terminal that has not reported yet.
        field.events.clear();
        field.ic().focusOut();
        field.ic().focusIn();
        field.setPrimary("ghbdtn");
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        fromTerminal = field.events;

        // Back in a text field whose text has not changed the primary selection counts.
        field.events.clear();
        field.report("end", 3, 3);
        field.ic().focusOut();
        field.ic().focusIn();
        field.report("end", 3, 3);
        field.setPrimary("ghbdtn");
        field.pressWith(FcitxKey_Shift_L, FcitxKey_Pause);
        sameText = field.events;
    }});
    CHECK(late.empty());
    CHECK(fromTerminal.empty());
    CHECK(sameText == std::vector<std::string>{"commit привет"});
}

TEST_CASE("Ctrl Shift Pause writes the amount in Russian words") {
    for (const auto sym : {FcitxKey_Pause, FcitxKey_Break}) {
        bool consumed = false;
        std::vector<std::string> events;
        std::string im;
        run({[&](fcitx::Instance&, Field& field) {
                 field.switchTo("keyboard-ru");
                 field.reportSelected("247-23");
                 consumed = field.pressNumberHotkey(sym);
             },
             [&](fcitx::Instance&, Field& field) {
                 events = field.events;
                 im = field.im();
             }});
        CHECK(consumed);
        CHECK(events == std::vector<std::string>{"commit Двести сорок семь рублей 23 копейки"});
        CHECK(im == "keyboard-ru");
    }
}

TEST_CASE("Ctrl Shift Pause writes the amount in English words") {
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
        field.reportSelected("$247-23");
        field.pressNumberHotkey();
        events = field.events;
        im = field.im();
    }});
    CHECK(events == std::vector<std::string>{"commit Two hundred forty-seven dollars 23 cents"});
    CHECK(im == "keyboard-us");
}

TEST_CASE("Number hotkey with nothing to write does nothing") {
    std::vector<bool> consumed;
    std::vector<std::string> ims;
    std::vector<std::string> events;
    const auto press = [&](Field& field) {
        consumed.push_back(field.pressNumberHotkey());
        ims.push_back(field.im());
    };
    run({[&](fcitx::Instance&, Field& field) {
             field.reportNothingSelected();
             press(field);
             field.reportSelected("abc");
             press(field);
             field.reportSelected("247");
             field.switchTo("punto-test-other");
             press(field);
             field.switchTo("keyboard-us");
             field.ic().setCapabilityFlags(field.ic().capabilityFlags() | fcitx::CapabilityFlag::Password);
             field.reportSelected("247");
             press(field);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(consumed == std::vector<bool>(4, true));
    CHECK(ims == std::vector<std::string>{"keyboard-us", "keyboard-us", "punto-test-other", "keyboard-us"});
    CHECK(events.empty());
}

TEST_CASE("Number hotkey reaches the application when off") {
    bool consumed = true;
    std::vector<std::string> events;
    run({[&](fcitx::Instance& instance, Field& field) {
             set_enabled(instance, false);
             field.reportSelected("247");
             consumed = field.pressNumberHotkey();
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK_FALSE(consumed);
    CHECK(events == std::vector<std::string>{"key Pause"});
}

TEST_CASE("Changed number hotkey works") {
    bool f12Consumed = false;
    std::vector<std::string> events;
    bool pauseConsumed = true;
    run({[&](fcitx::Instance& instance, Field& field) {
        set_option(instance, "NumberToWordsKeys/0", "F12");
        field.reportSelected("247");
        f12Consumed = field.press(key_with_code(FcitxKey_F12));
        events = field.events;
        pauseConsumed = field.pressNumberHotkey();
    }});
    CHECK(f12Consumed);
    CHECK(events == std::vector<std::string>{"commit Two hundred forty-seven"});
    CHECK_FALSE(pauseConsumed);
}

TEST_CASE("Holding the number hotkey acts once") {
    std::vector<bool> consumed;
    std::vector<std::string> events;
    run({[&](fcitx::Instance&, Field& field) {
             const fcitx::Key hotkey(FcitxKey_Pause, fcitx::KeyState::Ctrl_Shift, kPause.code());
             field.reportSelected("247");
             field.hold(FcitxKey_Control_L);
             field.hold(FcitxKey_Shift_L);
             consumed.push_back(field.pressOnly(hotkey));
             field.reportNothingSelected();
             consumed.push_back(field.pressOnly(repeated(hotkey)));
             consumed.push_back(field.press(repeated(hotkey)));
             field.release(FcitxKey_Shift_L, fcitx::KeyState::Ctrl);
             field.release(FcitxKey_Control_L);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(consumed == std::vector<bool>(3, true));
    CHECK(events == std::vector<std::string>{"commit Two hundred forty-seven"});
}

TEST_CASE("Modifiers released first do not switch the layout") {
    std::vector<std::string> events;
    std::string afterHotkey;
    std::string afterTap;
    run({[&](fcitx::Instance& instance, Field& field) {
             fcitx::RawConfig config;
             config.setValueByPath("Hotkey/EnumerateForwardKeys/0", "Control+Shift_L");
             instance.globalConfig().load(config, true);
             const auto hold = [&] {
                 field.hold(FcitxKey_Control_L);
                 field.hold(FcitxKey_Shift_L, fcitx::KeyState::Ctrl);
             };
             const auto release = [&] {
                 field.release(FcitxKey_Shift_L, fcitx::KeyState::Ctrl);
                 field.release(FcitxKey_Control_L);
             };
             field.reportSelected("247");
             hold();
             field.pressOnly(fcitx::Key(FcitxKey_Pause, fcitx::KeyState::Ctrl_Shift, kPause.code()));
             release();
             field.releaseKey(kPause);
             events = field.events;
             afterHotkey = field.im();
             hold();
             release();
             afterTap = field.im();
         }});
    CHECK(events == std::vector<std::string>{"commit Two hundred forty-seven"});
    CHECK(afterHotkey == "keyboard-us");
    CHECK(afterTap == "keyboard-ru");
}

TEST_CASE("Number hotkey again restores the number") {
    std::vector<std::string> whileHeld;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance&, Field& field) {
             field.switchTo("keyboard-ru");
             field.reportSelected("247-23");
             field.pressNumberHotkey();
             field.reportNothingSelected();
             field.events.clear();
             field.hold(FcitxKey_Control_L);
             field.hold(FcitxKey_Shift_L);
             field.press(fcitx::Key(FcitxKey_Pause, fcitx::KeyState::Ctrl_Shift, kPause.code()));
             field.release(FcitxKey_Shift_L, fcitx::KeyState::Ctrl);
         },
         [&](fcitx::Instance&, Field& field) {
             whileHeld = field.events;
             field.release(FcitxKey_Control_L);
         },
         [](fcitx::Instance&, Field&) {},  // 35 BackSpaces take longer than one step
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(whileHeld.empty());
    CHECK(events == backspaces_then(35, "247-23"));
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Hotkey reaches a listed program") {
    bool consumed = true;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance& instance, Field& field) {
             set_excluded(instance, kProgram);
             field.type("ghbdtn");
             field.events.clear();
             consumed = field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK_FALSE(consumed);
    CHECK(events == std::vector<std::string>{"key Pause"});
    CHECK(im == "keyboard-us");
}

TEST_CASE("Selection hotkeys reach a listed program") {
    std::vector<std::string> expected;
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance& instance, Field& field) {
             set_excluded(instance, kProgram);
             for (const auto& key : selection_hotkeys(instance)) {
                 field.reportSelected("ghbdtn");
                 field.press(key);
                 expected.push_back("key " + fcitx::Key::keySymToString(key.sym()));
             }
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(expected.size() >= 6);  // four actions, two of them with a second key
    CHECK(events == expected);
    CHECK(im == "keyboard-us");
}

TEST_CASE("Program that is not listed is converted") {
    std::vector<std::string> events;
    run({[&](fcitx::Instance& instance, Field& field) {
             set_excluded(instance, "another-app");
             field.type("ghbdtn");
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }});
    CHECK(events == backspaces_then(6, "привет"));
}

TEST_CASE("Text typed in a listed program is not converted") {
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance& instance, Field& field) {
             set_excluded(instance, kProgram);
             field.type("ghbdtn");
             set_excluded(instance, "");
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(events.empty());
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Fcitx5 starts with a saved list") {
    bool consumed = true;
    std::vector<std::string> events;
    run({[&](fcitx::Instance&, Field& field) {
             field.type("ghbdtn");
             field.events.clear();
             consumed = field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) { events = field.events; }},
        "[ExcludedPrograms]\n0=punto-test-app\n");
    CHECK_FALSE(consumed);
    CHECK(events == std::vector<std::string>{"key Pause"});
}

TEST_CASE("Listing a program finishes a started conversion") {
    std::vector<std::string> atListing;
    std::vector<std::string> afterDelay;
    run({[&](fcitx::Instance& instance, Field& field) {
             field.type("ghbdtn");
             field.events.clear();
             field.press(kPause);
             set_excluded(instance, kProgram);
             atListing = field.events;
         },
         [&](fcitx::Instance&, Field& field) { afterDelay = field.events; }});
    CHECK(atListing == backspaces_then(6, "привет"));
    CHECK(afterDelay == atListing);
}

TEST_CASE("Settings change forgets the word") {
    std::vector<std::string> events;
    std::string im;
    run({[&](fcitx::Instance& instance, Field& field) {
             field.type("ghbdtn");
             set_excluded(instance, "another-app");
             field.events.clear();
             field.press(kPause);
         },
         [&](fcitx::Instance&, Field& field) {
             events = field.events;
             im = field.im();
         }});
    CHECK(events.empty());
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Last used program is reported") {
    std::vector<std::string> reported;
    run({[&](fcitx::Instance& instance, Field& field) {
        field.type("g");
        reported.push_back(last_program(instance));
        set_excluded(instance, kProgram);
        reported.push_back(last_program(instance));
    }});
    CHECK(reported == std::vector<std::string>{"punto-test-app False", "punto-test-app True"});
}

TEST_CASE("Last used program is reported while off") {
    std::string reported;
    run({[&](fcitx::Instance& instance, Field& field) {
        set_enabled(instance, false);
        field.type("g");
        reported = last_program(instance);
    }});
    CHECK(reported == "punto-test-app False");
}

TEST_CASE("Focus alone does not change the last used program") {
    std::vector<std::string> reported;
    run({[&](fcitx::Instance& instance, Field& field) {
        field.type("g");
        field.ic().focusOut();
        Field other(instance, "another-app");
        reported.push_back(last_program(instance));
        other.type("g");
        reported.push_back(last_program(instance));
    }});
    CHECK(reported == std::vector<std::string>{"punto-test-app False", "another-app False"});
}

TEST_CASE("Key in a program without a name") {
    std::vector<std::string> reported;
    run({[&](fcitx::Instance& instance, Field& field) {
        field.type("g");
        reported.push_back(last_program(instance));
        Field nameless(instance, "");
        nameless.type("g");
        reported.push_back(last_program(instance));
    }});
    CHECK(reported == std::vector<std::string>{"punto-test-app False", " False"});
}

TEST_CASE("Program is listed from outside") {
    std::string saved;
    std::vector<std::string> listed;
    fcitx::RawConfig config;
    bool consumed = true;
    run({[&](fcitx::Instance& instance, Field& field) {
            request_exclusion(instance, kProgram, "True");
            request_exclusion(instance, kProgram, "True");
            saved = saved_conf();
            listed = excluded_programs(instance);
            instance.addonManager().addon("punto")->getConfig()->save(config);
            field.type("ghbdtn");
            consumed = field.press(key_with_code(FcitxKey_F12));
        }},
        "[ConvertKeys]\n0=F12\n");
    CHECK(listed == std::vector<std::string>{kProgram});
    CHECK_FALSE(consumed);
    const auto entry = saved.find("[ExcludedPrograms]\n0=punto-test-app\n");
    CHECK(entry != std::string::npos);
    CHECK(saved.find(kProgram) == saved.rfind(kProgram));  // saved once
    CHECK(saved.find("[ConvertKeys]\n0=F12\n") != std::string::npos);
    CHECK(saved.find("Name=") == std::string::npos);
    CHECK(config.valueByPath("Name") == nullptr);
}

TEST_CASE("Program is removed from outside") {
    std::vector<std::string> left;
    run({[&](fcitx::Instance& instance, Field&) {
        fcitx::RawConfig config;
        config.setValueByPath("ExcludedPrograms/0", "Kate");
        config.setValueByPath("ExcludedPrograms/1", "org.kde.kate");
        config.setValueByPath("ExcludedPrograms/2", "firefox");
        instance.addonManager().addon("punto")->setConfig(config);
        request_exclusion(instance, "org.kde.kate", "False");
        left = excluded_programs(instance);
    }});
    CHECK(left == std::vector<std::string>{"firefox"});
}

TEST_CASE("Last program is removed from the list") {
    std::vector<std::string> left{"not read"};
    std::string saved;
    run({[&](fcitx::Instance& instance, Field&) {
            request_exclusion(instance, "kate", "False");
            instance.addonManager().addon("punto")->reloadConfig();
            left = excluded_programs(instance);
            saved = saved_conf();
        }},
        "[ExcludedPrograms]\n0=kate\n");
    CHECK(left.empty());
    CHECK(saved.find("kate") == std::string::npos);
}

TEST_CASE("Incomplete request changes nothing") {
    std::vector<std::vector<std::string>> lists;
    run({[&](fcitx::Instance& instance, Field&) {
        set_excluded(instance, "kate");
        request_exclusion(instance, "", "True");
        lists.push_back(excluded_programs(instance));
        request_exclusion(instance, " ", "True");
        lists.push_back(excluded_programs(instance));
        request_exclusion(instance, "kate", "");
        lists.push_back(excluded_programs(instance));
    }});
    CHECK(lists == std::vector<std::vector<std::string>>(3, {"kate"}));
}

#ifdef PUNTO_TEST_LOCALE_DIR
// Makes the test program show texts as on a Russian system.
void use_russian_texts() {
    REQUIRE(setenv("LOCPATH", PUNTO_TEST_LOCALE_DIR, 1) == 0);
    REQUIRE(unsetenv("LANGUAGE") == 0);
    REQUIRE(std::setlocale(LC_CTYPE, "ru_RU.UTF-8") != nullptr);
    REQUIRE(std::setlocale(LC_MESSAGES, "ru_RU.UTF-8") != nullptr);
}

TEST_CASE("Decimal separator comes from the locale") {
    REQUIRE(setenv("LOCPATH", PUNTO_TEST_LOCALE_DIR, 1) == 0);
    REQUIRE(std::setlocale(LC_NUMERIC, "ru_RU.UTF-8") != nullptr);
    std::vector<std::string> comma;
    std::vector<std::string> dot;
    run({[&](fcitx::Instance&, Field& field) {
             field.switchTo("keyboard-ru");
             field.reportSelected("247,23");
             field.pressNumberHotkey();
             comma = field.events;
             field.events.clear();
             field.reportSelected("247.23");
             field.pressNumberHotkey();
         },
         [&](fcitx::Instance&, Field& field) { dot = field.events; }});
    CHECK(comma == std::vector<std::string>{"commit Двести сорок семь рублей 23 копейки"});
    CHECK(dot.empty());
}

TEST_CASE("Settings are Russian on a Russian system") {
    use_russian_texts();
    Labels labels;
    run({[&](fcitx::Instance& instance, Field&) { labels = option_labels(instance); }});
    REQUIRE_FALSE(labels.empty());
    CHECK(labels.front().second == "Включено");
    for (const auto& [option, label] : labels) {
        INFO(option << ": " << label);
        CHECK(is_russian(label));
    }
}

TEST_CASE("Addon list describes Punto in the system language") {
    use_russian_texts();
    std::string name;
    std::string russian;
    std::string english;
    run({[&](fcitx::Instance& instance, Field&) {
        const auto* info = instance.addonManager().addonInfo("punto");
        name = info->name().match();
        russian = info->comment().match();
        REQUIRE(std::setlocale(LC_MESSAGES, "C") != nullptr);
        english = info->comment().match();
    }});
    CHECK(name == "Punto");
    INFO(russian);
    CHECK(is_russian(russian));
    CHECK(english == "Converts the last word typed in the wrong layout");
}
#endif

TEST_CASE("Settings are English on other systems") {
    Labels labels;
    run({[&](fcitx::Instance& instance, Field&) { labels = option_labels(instance); }});
    REQUIRE_FALSE(labels.empty());
    CHECK(labels.front().second == "Enabled");
    for (const auto& [option, label] : labels) {
        INFO(option << ": " << label);
        CHECK_FALSE(label.empty());
        CHECK_FALSE(is_russian(label));
    }
}
