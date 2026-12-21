// In-process tests of the Punto addon: a real Fcitx5 Instance with the test frontend, the test UI, the
// test input method `puntotestim` and the addon under test. ctest runs every
// test case in its own process, so each process creates one Instance.

#include <catch2/catch_test_macros.hpp>

#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/eventdispatcher.h>
#include <fcitx-utils/key.h>
#include <fcitx-utils/testing.h>
#include <fcitx/addonmanager.h>
#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputmethodgroup.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx/instance.h>
#include <testfrontend_public.h>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace {

// A key as a real frontend sends it: keysym plus the X11 keycode (evdev code + 8). Fcitx5 translates
// keys through the layout of the active input method by keycode, so a key without one becomes NoSymbol
// as soon as `keyboard-ru` is active.
fcitx::Key key_with_code(fcitx::KeySym sym) {
    static const std::string letters = "qwertyuiopasdfghjklzxcvbnm";
    static const int codes[] = {24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 38, 39, 40,
                                41, 42, 43, 44, 45, 46, 52, 53, 54, 55, 56, 57, 58};
    int code = 0;
    if (sym == FcitxKey_Pause) {
        code = 127;
    } else if (sym == FcitxKey_F12) {
        code = 96;
    } else if (const auto pos = letters.find(static_cast<char>(sym)); pos != std::string::npos) {
        code = codes[pos];
    }
    return fcitx::Key(sym, fcitx::KeyStates(), code);
}

// One focused input field of the test frontend inside a running Instance.
class Field {
public:
    Field(fcitx::Instance& instance, fcitx::AddonInstance& frontend)
        : instance_(instance), frontend_(frontend) {
        uuid_ = frontend_.call<fcitx::ITestFrontend::createInputContext>("punto-test-app");
        ic_ = instance_.inputContextManager().findByUUID(uuid_);
        ic_->focusIn();
        forwardWatcher_ = instance_.watchEvent(
            fcitx::EventType::InputContextForwardKey, fcitx::EventWatcherPhase::Default,
            [this](fcitx::Event& event) {
                auto& forward = static_cast<fcitx::ForwardKeyEvent&>(event);
                if (!forward.isRelease()) {
                    events.push_back("forward " + fcitx::Key::keySymToString(forward.rawKey().sym()));
                }
            });
        commitWatcher_ = instance_.watchEvent(
            fcitx::EventType::InputContextCommitString, fcitx::EventWatcherPhase::Default,
            [this](fcitx::Event& event) {
                events.push_back("commit " + static_cast<fcitx::CommitStringEvent&>(event).text());
            });
    }

    // Presses and releases `key`; returns whether the press was consumed.
    bool press(const fcitx::Key& key) {
        const bool consumed = frontend_.call<fcitx::ITestFrontend::sendKeyEvent>(uuid_, key, false);
        frontend_.call<fcitx::ITestFrontend::sendKeyEvent>(uuid_, key, true);
        return consumed;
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

    // Forwarded key presses and committed texts, in order.
    std::vector<std::string> events;

private:
    fcitx::Instance& instance_;
    fcitx::AddonInstance& frontend_;
    fcitx::ICUUID uuid_{};
    fcitx::InputContext* ic_ = nullptr;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> forwardWatcher_;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> commitWatcher_;
};

// Starts an Instance with the addon, sets the group to `keyboard-us`, `keyboard-ru`,
// `punto-test-other`, creates a focused field and runs `body` inside the event loop.
void run(const std::function<void(fcitx::Instance&, Field&)>& body) {
    fcitx::setupTestingEnvironment("/", {PUNTO_ADDON_DIR, PUNTO_TESTIM_DIR}, {PUNTO_TEST_DATA_DIR});
    char arg0[] = "punto_fcitx5_tests";
    char arg1[] = "--disable=all";
    char arg2[] = "--enable=testfrontend,testui,puntotestim,punto";
    char* argv[] = {arg0, arg1, arg2};
    fcitx::Instance instance(3, argv);
    instance.addonManager().registerDefaultLoader(nullptr);
    fcitx::EventDispatcher dispatcher;
    dispatcher.attach(&instance.eventLoop());
    dispatcher.schedule([&instance, &body] {
        auto group = instance.inputMethodManager().currentGroup();
        group.inputMethodList().clear();
        for (const char* name : {"keyboard-us", "keyboard-ru", "punto-test-other"}) {
            group.inputMethodList().emplace_back(name);
        }
        group.setDefaultInputMethod("");
        instance.inputMethodManager().setGroup(std::move(group));
        auto* frontend = instance.addonManager().addon("testfrontend");
        Field field(instance, *frontend);
        body(instance, field);
        instance.exit();
    });
    instance.exec();
}

const fcitx::Key kPause = key_with_code(FcitxKey_Pause);

std::vector<std::string> backspaces_then(std::size_t count, const std::string& commit) {
    std::vector<std::string> events(count, "forward BackSpace");
    events.push_back("commit " + commit);
    return events;
}

}  // namespace

TEST_CASE("Pause converts the typed word") {
    std::string startIm;
    bool consumed = false;
    std::vector<std::string> events;
    std::string im;
    run([&](fcitx::Instance&, Field& field) {
        startIm = field.im();
        field.type("ghbdtn");
        field.events.clear();
        consumed = field.press(kPause);
        events = field.events;
        im = field.im();
    });
    CHECK(startIm == "keyboard-us");
    CHECK(consumed);
    CHECK(events == backspaces_then(6, "привет"));
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Pause again restores the word") {
    bool consumed = false;
    std::vector<std::string> events;
    std::string im;
    run([&](fcitx::Instance&, Field& field) {
        field.type("ghbdtn");
        field.press(kPause);
        field.events.clear();
        consumed = field.press(kPause);
        events = field.events;
        im = field.im();
    });
    CHECK(consumed);
    CHECK(events == backspaces_then(6, "ghbdtn"));
    CHECK(im == "keyboard-us");
}

TEST_CASE("Pause with nothing typed switches the layout") {
    std::string startIm;
    bool consumed = false;
    std::vector<std::string> events;
    std::string im;
    run([&](fcitx::Instance&, Field& field) {
        startIm = field.im();
        field.events.clear();
        consumed = field.press(kPause);
        events = field.events;
        im = field.im();
    });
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
    run([&](fcitx::Instance&, Field& field) {
        field.switchTo("punto-test-other");
        startIm = field.im();
        field.type("ghbdtn");
        field.events.clear();
        consumed = field.press(kPause);
        events = field.events;
        im = field.im();
    });
    CHECK(startIm == "punto-test-other");
    CHECK(consumed);
    CHECK(events.empty());
    CHECK(im == "punto-test-other");
}

TEST_CASE("Focus change forgets the word") {
    std::vector<std::string> events;
    std::string im;
    run([&](fcitx::Instance&, Field& field) {
        field.type("ghbdtn");
        field.ic().focusOut();
        field.ic().focusIn();
        field.events.clear();
        field.press(kPause);
        events = field.events;
        im = field.im();
    });
    CHECK(events.empty());
    CHECK(im == "keyboard-ru");
}

TEST_CASE("Manual layout switch forgets the word") {
    std::vector<std::string> events;
    std::string im;
    run([&](fcitx::Instance&, Field& field) {
        field.type("ghbdtn");
        field.switchTo("keyboard-ru");
        field.events.clear();
        field.press(kPause);
        events = field.events;
        im = field.im();
    });
    CHECK(events.empty());
    CHECK(im == "keyboard-us");
}

TEST_CASE("Text committed by the input method is tracked") {
    std::vector<std::string> typed;
    std::vector<std::string> events;
    run([&](fcitx::Instance&, Field& field) {
        field.type("x");  // the test input method consumes `x` and commits `gh`
        typed = field.events;
        field.events.clear();
        field.press(kPause);
        events = field.events;
    });
    CHECK(typed == std::vector<std::string>{"commit gh"});
    CHECK(events == backspaces_then(2, "пр"));
}

TEST_CASE("Changed hotkey converts") {
    bool f12Consumed = false;
    std::vector<std::string> events;
    bool pauseConsumed = true;
    run([&](fcitx::Instance& instance, Field& field) {
        fcitx::RawConfig config;
        config.setValueByPath("ConvertKeys/0", "F12");
        instance.addonManager().addon("punto")->setConfig(config);
        field.type("ghbdtn");
        field.events.clear();
        f12Consumed = field.press(key_with_code(FcitxKey_F12));
        events = field.events;
        pauseConsumed = field.press(kPause);
    });
    CHECK(f12Consumed);
    CHECK(events == backspaces_then(6, "привет"));
    CHECK_FALSE(pauseConsumed);
}
