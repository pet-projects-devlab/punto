#include "punto_addon.hpp"

#include <fcitx-config/iniparser.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>

#include <optional>
#include <string>

namespace punto::fcitx5 {

namespace {

constexpr const char* kConfigFile = "conf/punto.conf";
constexpr const char* kUs = "keyboard-us";
constexpr const char* kRu = "keyboard-ru";
constexpr int kBackSpaceCode = 22;  // evdev KEY_BACKSPACE (14) + 8

// Runs an event handler; an exception must not escape into Fcitx5 and end the whole process.
template <typename F>
void guarded(F&& handler) noexcept {
    try {
        handler();
    } catch (...) {
    }
}

std::optional<Layout> layout_of(const std::string& inputMethod) {
    if (inputMethod == kUs) {
        return Layout::Us;
    }
    if (inputMethod == kRu) {
        return Layout::Ru;
    }
    return std::nullopt;
}

KeyInput key_input(const fcitx::Key& key) {
    const auto states = key.states();
    return KeyInput{static_cast<std::uint32_t>(key.sym()), states.test(fcitx::KeyState::Ctrl),
                    states.test(fcitx::KeyState::Alt), states.test(fcitx::KeyState::Super),
                    fcitx::Key::keySymToUTF8(key.sym())};
}

}  // namespace

PuntoAddon::PuntoAddon(fcitx::Instance* instance) : instance_(instance) {
    reloadConfig();
    watchers_.push_back(instance_->watchEvent(
        fcitx::EventType::InputContextKeyEvent, fcitx::EventWatcherPhase::PreInputMethod,
        [this](fcitx::Event& event) {
            guarded([&] { onKeyBeforeInputMethod(static_cast<fcitx::KeyEvent&>(event)); });
        }));
    watchers_.push_back(instance_->watchEvent(
        fcitx::EventType::InputContextKeyEvent, fcitx::EventWatcherPhase::PostInputMethod,
        [this](fcitx::Event& event) {
            guarded([&] { onKeyAfterInputMethod(static_cast<fcitx::KeyEvent&>(event)); });
        }));
    for (const auto type : {fcitx::EventType::InputContextFocusIn, fcitx::EventType::InputContextFocusOut,
                            fcitx::EventType::InputContextReset,
                            fcitx::EventType::InputContextSwitchInputMethod}) {
        watchers_.push_back(instance_->watchEvent(type, fcitx::EventWatcherPhase::Default,
                                                  [this](fcitx::Event&) {
                                                      if (!converting_) {
                                                          session_.reset();
                                                      }
                                                  }));
    }
    watchers_.push_back(instance_->watchEvent(
        fcitx::EventType::InputContextCommitString, fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event& event) {
            if (!converting_) {
                guarded([&] { session_.commit(static_cast<fcitx::CommitStringEvent&>(event).text()); });
            }
        }));
}

void PuntoAddon::setConfig(const fcitx::RawConfig& config) {
    config_.load(config, true);
    fcitx::safeSaveAsIni(config_, kConfigFile);
}

void PuntoAddon::reloadConfig() {
    fcitx::readAsIni(config_, kConfigFile);
}

void PuntoAddon::onKeyBeforeInputMethod(fcitx::KeyEvent& event) {
    if (converting_ || event.isRelease() || !event.key().checkKeyList(*config_.convertKeys)) {
        return;
    }
    event.filterAndAccept();
    convert(event.inputContext());
}

void PuntoAddon::onKeyAfterInputMethod(fcitx::KeyEvent& event) {
    if (converting_ || event.isRelease() || event.filtered()) {
        return;
    }
    session_.key(key_input(event.key()));
}

void PuntoAddon::convert(fcitx::InputContext* ic) {
    const auto current = layout_of(instance_->inputMethod(ic));
    if (!current) {
        return;
    }
    const auto command = session_.convert(*current);
    // Clears the guard even if a Fcitx5 call throws, so the addon never stays deaf to its events.
    struct Guard {
        bool& flag;
        explicit Guard(bool& f) : flag(f) { flag = true; }
        ~Guard() { flag = false; }
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;
    } guard{converting_};
    // BackSpace with its X11 keycode: XIM clients look keys up by keycode.
    const fcitx::Key backspace(FcitxKey_BackSpace, fcitx::KeyStates(), kBackSpaceCode);
    for (std::size_t i = 0; i < command.erase; ++i) {
        ic->forwardKey(backspace, false);
        ic->forwardKey(backspace, true);
    }
    if (!command.insert.empty()) {
        ic->commitString(command.insert);
    }
    instance_->setCurrentInputMethod(ic, command.switch_to == Layout::Us ? kUs : kRu, false);
}

fcitx::AddonInstance* PuntoAddonFactory::create(fcitx::AddonManager* manager) {
    return new PuntoAddon(manager->instance());
}

}  // namespace punto::fcitx5

FCITX_ADDON_FACTORY(punto::fcitx5::PuntoAddonFactory)
