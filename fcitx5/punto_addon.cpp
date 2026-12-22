#include "punto_addon.hpp"

#include <fcitx-config/iniparser.h>
#include <fcitx-utils/log.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>

#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <utility>

namespace punto::fcitx5 {

namespace {

constexpr const char* kConfigFile = "conf/punto.conf";
constexpr const char* kUs = "keyboard-us";
constexpr const char* kRu = "keyboard-ru";
constexpr int kBackSpaceCode = 22;  // evdev KEY_BACKSPACE (14) + 8
// Delay of the commit after the forwarded BackSpaces.
constexpr std::uint64_t kCommitDelayUs = 30'000;
// Timer accuracy: 0 would mean the sd-event default of 250 ms, letting the commit slip far past 30 ms.
constexpr std::uint64_t kTimerAccuracyUs = 1000;

// Runs an event handler; an exception must not escape into Fcitx5 and end the whole process.
template <typename F>
void guarded(F&& handler) noexcept {
    try {
        handler();
    } catch (const std::exception& e) {
        FCITX_ERROR() << "Punto: " << e.what();
    } catch (...) {
        FCITX_ERROR() << "Punto: unknown exception";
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
    // Before the first reloadConfig(): a configuration saved as off flushes the pending commit.
    commitTimer_ = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + kCommitDelayUs, kTimerAccuracyUs,
        [this](fcitx::EventSourceTime*, std::uint64_t) {
            guarded([&] { flushPendingCommit(); });
            return true;
        });
    commitTimer_->setEnabled(false);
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
    watchers_.push_back(instance_->watchEvent(
        fcitx::EventType::InputContextFocusOut, fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event& event) {
            guarded([&] {
                if (static_cast<fcitx::InputContextEvent&>(event).inputContext() == pendingField_.get()) {
                    flushPendingCommit();
                }
            });
        }));
    for (const auto type : {fcitx::EventType::InputContextFocusIn, fcitx::EventType::InputContextFocusOut,
                            fcitx::EventType::InputContextReset,
                            fcitx::EventType::InputContextSwitchInputMethod}) {
        watchers_.push_back(instance_->watchEvent(type, fcitx::EventWatcherPhase::Default,
                                                  [this](fcitx::Event&) {
                                                      if (!converting_) {
                                                          session_.reset();
                                                          lastKeyText_.clear();
                                                      }
                                                  }));
    }
    watchers_.push_back(instance_->watchEvent(
        fcitx::EventType::InputContextCommitString, fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event& event) {
            guarded([&] { onCommit(static_cast<fcitx::CommitStringEvent&>(event).text()); });
        }));
}

void PuntoAddon::setConfig(const fcitx::RawConfig& config) {
    config_.load(config, true);
    applyConfig();
    fcitx::safeSaveAsIni(config_, kConfigFile);
}

void PuntoAddon::reloadConfig() {
    fcitx::readAsIni(config_, kConfigFile);
    applyConfig();
}

void PuntoAddon::applyConfig() {
    if (*config_.enabled) {
        return;
    }
    // The BackSpaces of a started conversion have already been sent, so its text must follow.
    guarded([&] { flushPendingCommit(); });
    session_.reset();
    lastKeyText_.clear();
}

void PuntoAddon::onKeyBeforeInputMethod(fcitx::KeyEvent& event) {
    if (event.isRelease()) {
        return;
    }
    // Own commits of the previous key were delivered when its event blocker ended, and timer commits
    // are delivered at once; anything still expected now was lost or changed (e.g. by a commit filter).
    ownCommits_.clear();
    if (!*config_.enabled) {
        return;
    }
    lastKeyText_.clear();
    // A key pressed before the delayed commit gets the converted text in front of it.
    flushPendingCommit();
    if (!event.key().checkKeyList(*config_.convertKeys)) {
        return;
    }
    event.filterAndAccept();
    convert(event.inputContext());
}

void PuntoAddon::onKeyAfterInputMethod(fcitx::KeyEvent& event) {
    if (!*config_.enabled || event.isRelease() || event.filtered()) {
        return;
    }
    const auto input = key_input(event.key());
    session_.key(input);
    lastKeyText_ = input.text;
}

void PuntoAddon::onCommit(const std::string& text) {
    if (!ownCommits_.empty() && ownCommits_.front() == text) {
        ownCommits_.pop_front();
        return;
    }
    if (!*config_.enabled) {
        return;
    }
    if (!lastKeyText_.empty() && lastKeyText_ == text) {
        lastKeyText_.clear();  // the key's own character, committed by Fcitx5: already tracked
        return;
    }
    session_.commit(text);
}

void PuntoAddon::convert(fcitx::InputContext* ic) {
    const auto current = layout_of(instance_->inputMethod(ic));
    if (!current) {
        return;
    }
    const auto command = session_.convert(*current);
    // BackSpace with its X11 keycode: XIM clients look keys up by keycode.
    const fcitx::Key backspace(FcitxKey_BackSpace, fcitx::KeyStates(), kBackSpaceCode);
    for (std::size_t i = 0; i < command.erase; ++i) {
        ic->forwardKey(backspace, false);
        ic->forwardKey(backspace, true);
    }
    if (!command.insert.empty()) {
        pendingField_ = ic->watch();
        pendingText_ = command.insert;
        commitTimer_->setTime(fcitx::now(CLOCK_MONOTONIC) + kCommitDelayUs);
        commitTimer_->setOneShot();
    }
    // Clears the flag even if a Fcitx5 call throws, so the addon never stays deaf to resets.
    struct Guard {
        bool& flag;
        explicit Guard(bool& f) : flag(f) { flag = true; }
        ~Guard() { flag = false; }
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;
    } guard{converting_};
    instance_->setCurrentInputMethod(ic, command.switch_to == Layout::Us ? kUs : kRu, false);
}

void PuntoAddon::flushPendingCommit() {
    commitTimer_->setEnabled(false);
    if (pendingText_.empty()) {
        return;
    }
    auto* ic = pendingField_.get();
    auto text = std::move(pendingText_);
    pendingText_.clear();
    pendingField_.unwatch();
    if (ic == nullptr) {
        return;  // the field is gone: nothing to commit into
    }
    ownCommits_.push_back(text);
    ic->commitString(text);
}

fcitx::AddonInstance* PuntoAddonFactory::create(fcitx::AddonManager* manager) {
    return new PuntoAddon(manager->instance());
}

}  // namespace punto::fcitx5

FCITX_ADDON_FACTORY(punto::fcitx5::PuntoAddonFactory)
