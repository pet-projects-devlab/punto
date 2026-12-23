#include "punto_addon.hpp"

#include <fcitx-config/iniparser.h>
#include <fcitx-utils/i18n.h>
#include <fcitx-utils/log.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <clipboard_public.h>
#include <punto/programs.hpp>

#include <algorithm>
#include <clocale>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <utility>

namespace punto::fcitx5 {

namespace {

constexpr const char* kConfigFile = "conf/punto.conf";
// Path of the last used program below the addon configuration.
constexpr const char* kProgramPath = "program";
constexpr const char* kUs = "keyboard-us";
constexpr const char* kRu = "keyboard-ru";
constexpr int kBackSpaceCode = 22;  // evdev KEY_BACKSPACE (14) + 8
constexpr int kControlCode = 37;    // evdev KEY_LEFTCTRL (29) + 8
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

Modifiers modifiers(fcitx::KeyStates states) {
    return Modifiers{states.test(fcitx::KeyState::Ctrl), states.test(fcitx::KeyState::Alt),
                     states.test(fcitx::KeyState::Shift), states.test(fcitx::KeyState::Super)};
}

}  // namespace

FcitxPort::FcitxPort(fcitx::Instance* instance, std::function<void(Timer)> expired) : instance_(instance) {
    const auto create = [&](Timer timer) {
        auto event = instance_->eventLoop().addTimeEvent(
            CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC), kTimerAccuracyUs,
            [expired, timer](fcitx::EventSourceTime*, std::uint64_t) {
                expired(timer);
                return true;
            });
        event->setEnabled(false);
        return event;
    };
    commitTimer_ = create(Timer::Commit);
    undoTimer_ = create(Timer::Undo);
}

FieldId FcitxPort::fieldId(const fcitx::InputContext* ic) {
    const auto& uuid = ic->uuid();
    return FieldId(uuid.begin(), uuid.end());
}

fcitx::InputContext* FcitxPort::find(const FieldId& field) const {
    fcitx::ICUUID uuid{};
    if (field.size() != uuid.size()) {
        return nullptr;
    }
    std::copy(field.begin(), field.end(), uuid.begin());
    return instance_->inputContextManager().findByUUID(uuid);
}

fcitx::AddonInstance* FcitxPort::clipboard() const {
    return instance_->addonManager().addon("clipboard");
}

fcitx::EventSourceTime& FcitxPort::source(Timer timer) const {
    return timer == Timer::Commit ? *commitTimer_ : *undoTimer_;
}

void FcitxPort::commit(const FieldId& field, const std::string& text) {
    if (auto* ic = find(field)) {
        ic->commitString(text);
    }
}

void FcitxPort::erase(const FieldId& field, std::size_t count) {
    // BackSpace with its X11 keycode: XIM clients look keys up by keycode.
    const fcitx::Key backspace(FcitxKey_BackSpace, fcitx::KeyStates(), kBackSpaceCode);
    if (auto* ic = find(field)) {
        for (std::size_t i = 0; i < count; ++i) {
            ic->forwardKey(backspace, false);
            ic->forwardKey(backspace, true);
        }
    }
}

void FcitxPort::tap_control(const FieldId& field) {
    const fcitx::Key control(FcitxKey_Control_L, fcitx::KeyStates(), kControlCode);
    if (auto* ic = find(field)) {
        ic->forwardKey(control, false);
        ic->forwardKey(control, true);
    }
}

void FcitxPort::switch_layout(const FieldId& field, Layout layout) {
    if (auto* ic = find(field)) {
        instance_->setCurrentInputMethod(ic, layout == Layout::Us ? kUs : kRu, false);
    }
}

void FcitxPort::start_timer(Timer timer, std::chrono::microseconds delay) {
    auto& event = source(timer);
    event.setTime(fcitx::now(CLOCK_MONOTONIC) + static_cast<std::uint64_t>(delay.count()));
    event.setOneShot();
}

void FcitxPort::stop_timer(Timer timer) {
    source(timer).setEnabled(false);
}

void FcitxPort::clear_primary() {
    if (auto* module = clipboard()) {
        module->call<fcitx::IClipboard::setPrimary>("", "");
    }
}

bool FcitxPort::exists(const FieldId& field) {
    return find(field) != nullptr;
}

std::string FcitxPort::program(const FieldId& field) {
    const auto* ic = find(field);
    return ic != nullptr ? ic->program() : std::string{};
}

bool FcitxPort::password(const FieldId& field) {
    const auto* ic = find(field);
    return ic != nullptr && ic->capabilityFlags().test(fcitx::CapabilityFlag::Password);
}

std::optional<Report> FcitxPort::report(const FieldId& field) {
    const auto* ic = find(field);
    if (ic == nullptr || !ic->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) ||
        !ic->surroundingText().isValid()) {
        return std::nullopt;
    }
    const auto& held = ic->surroundingText();
    return Report{held.text(), held.cursor(), held.anchor()};
}

std::string FcitxPort::primary(const FieldId& field) {
    auto* ic = find(field);
    auto* module = clipboard();
    return ic != nullptr && module != nullptr ? module->call<fcitx::IClipboard::primary>(ic) : std::string{};
}

std::optional<Layout> FcitxPort::layout(const FieldId& field) {
    auto* ic = find(field);
    return ic != nullptr ? layout_of(instance_->inputMethod(ic)) : std::nullopt;
}

std::string FcitxPort::decimal_separator() {
    return std::localeconv()->decimal_point;
}

PuntoAddon::PuntoAddon(fcitx::Instance* instance)
    : instance_(instance),
      port_(instance, [this](Timer timer) { guarded([&] { controller_.timer_expired(timer); }); }),
      controller_(port_) {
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
        fcitx::EventType::InputContextFocusIn, fcitx::EventWatcherPhase::Default, [this](fcitx::Event& event) {
            guarded([&] {
                const auto* ic = static_cast<fcitx::InputContextEvent&>(event).inputContext();
                controller_.focus_in(FcitxPort::fieldId(ic));
            });
        }));
    watchers_.push_back(instance_->watchEvent(
        fcitx::EventType::InputContextFocusOut, fcitx::EventWatcherPhase::Default, [this](fcitx::Event& event) {
            guarded([&] {
                const auto* ic = static_cast<fcitx::InputContextEvent&>(event).inputContext();
                controller_.focus_out(FcitxPort::fieldId(ic));
            });
        }));
    for (const auto type :
         {fcitx::EventType::InputContextReset, fcitx::EventType::InputContextSwitchInputMethod}) {
        watchers_.push_back(instance_->watchEvent(
            type, fcitx::EventWatcherPhase::Default,
            [this](fcitx::Event&) { guarded([&] { controller_.reset(); }); }));
    }
    watchers_.push_back(instance_->watchEvent(
        fcitx::EventType::InputContextSurroundingTextUpdated, fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event& event) {
            guarded([&] {
                const auto* ic = static_cast<fcitx::InputContextEvent&>(event).inputContext();
                if (ic->hasFocus()) {
                    controller_.reported(FcitxPort::fieldId(ic));
                }
            });
        }));
    watchers_.push_back(instance_->watchEvent(
        fcitx::EventType::InputContextCommitString, fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event& event) {
            guarded([&] {
                const auto& commit = static_cast<fcitx::CommitStringEvent&>(event);
                controller_.committed(FcitxPort::fieldId(commit.inputContext()), commit.text());
            });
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

const fcitx::Configuration* PuntoAddon::getSubConfig(const std::string& path) const {
    if (path != kProgramPath) {
        return nullptr;
    }
    programReport_.name.setValue(controller_.last_program());
    programReport_.excluded.setValue(is_listed(*config_.excludedPrograms, controller_.last_program()));
    return &programReport_;
}

void PuntoAddon::setSubConfig(const std::string& path, const fcitx::RawConfig& config) {
    const auto* name = config.valueByPath("Name");
    const auto* excluded = config.valueByPath("Excluded");
    // A blank name is not even the same program as itself.
    if (path != kProgramPath || name == nullptr || excluded == nullptr || !same_program(*name, *name)) {
        return;
    }
    auto programs = *config_.excludedPrograms;
    if (*excluded == "True") {
        if (!is_listed(programs, *name)) {
            programs.push_back(*name);
        }
    } else if (*excluded == "False") {
        std::erase_if(programs, [&](const std::string& entry) { return same_program(entry, *name); });
    } else {
        return;
    }
    config_.excludedPrograms.setValue(std::move(programs));
    applyConfig();
    fcitx::safeSaveAsIni(config_, kConfigFile);
}

void PuntoAddon::applyConfig() {
    guarded([&] {
        controller_.configure(
            Settings{.enabled = *config_.enabled, .excluded_programs = *config_.excludedPrograms});
    });
}

void PuntoAddon::onKeyBeforeInputMethod(fcitx::KeyEvent& event) {
    const auto& raw = event.rawKey();
    if (event.isRelease()) {
        // The state of a release still has the released modifier itself.
        controller_.release(modifiers(raw.states().unset(fcitx::Key::keySymToStates(raw.sym()))));
        return;
    }
    const KeyPress key{key_input(event.key()), hotkey(event.key()), raw.code(),
                       raw.states().test(fcitx::KeyState::Repeat), modifiers(raw.states())};
    if (controller_.press(FcitxPort::fieldId(event.inputContext()), key)) {
        consume(event);
    }
}

void PuntoAddon::consume(fcitx::KeyEvent& event) {
    event.filterAndAccept();
    // Fcitx5 runs a hotkey made of modifiers only (e.g. AltTriggerKeys=Shift_L) when they are released and
    // no other key event reached its handler since their press. The consumed press never gets there, so an
    // event without a meaning does: a release, which input methods ignore, accepted from the start, so that
    // it is not forwarded to the application. It has the modifiers of the hotkey: they are still held, so
    // it does not start an undo that waits for their release.
    fcitx::KeyEvent other(event.inputContext(), fcitx::Key(FcitxKey_VoidSymbol, event.origKey().states()), true,
                          event.time());
    other.accept();
    instance_->postEvent(other);
}

void PuntoAddon::onKeyAfterInputMethod(fcitx::KeyEvent& event) {
    if (!event.isRelease() && !event.filtered()) {
        controller_.typed(FcitxPort::fieldId(event.inputContext()), key_input(event.key()));
    }
}

std::optional<Hotkey> PuntoAddon::hotkey(const fcitx::Key& key) const {
    if (key.checkKeyList(*config_.convertKeys)) {
        return Hotkey::ConvertWord;
    }
    if (key.checkKeyList(*config_.convertSelectionKeys)) {
        return Hotkey::ConvertSelection;
    }
    if (key.checkKeyList(*config_.invertCaseKeys)) {
        return Hotkey::InvertCase;
    }
    if (key.checkKeyList(*config_.transliterateKeys)) {
        return Hotkey::Transliterate;
    }
    if (key.checkKeyList(*config_.numberToWordsKeys)) {
        return Hotkey::NumberToWords;
    }
    return std::nullopt;
}

fcitx::AddonInstance* PuntoAddonFactory::create(fcitx::AddonManager* manager) {
    fcitx::registerDomain(FCITX_GETTEXT_DOMAIN, FCITX_INSTALL_LOCALEDIR);
    return new PuntoAddon(manager->instance());
}

}  // namespace punto::fcitx5

FCITX_ADDON_FACTORY(punto::fcitx5::PuntoAddonFactory)
