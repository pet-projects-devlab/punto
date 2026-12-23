#include "punto_addon.hpp"

#include <fcitx-config/iniparser.h>
#include <fcitx-utils/i18n.h>
#include <fcitx-utils/log.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>
#include <clipboard_public.h>
#include <punto/programs.hpp>

#include <algorithm>
#include <clocale>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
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
// Delay of the commit after the forwarded BackSpaces.
constexpr std::uint64_t kCommitDelayUs = 30'000;
// Time an application gets for each BackSpace of an undo before the original text follows.
constexpr std::uint64_t kUndoDelayPerCharacterUs = 1000;
// The application sees the release of a modifier only after Fcitx5: BackSpaces sent at once would still
// be taken for, say, Ctrl+BackSpace.
constexpr std::uint64_t kModifierReleaseDelayUs = 30'000;
// Longest text committed at once.
constexpr std::size_t kMaxCommitBytes = 1900;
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

// Length of the first piece of `text` to commit: at most kMaxCommitBytes, ending between characters.
std::size_t piece_length(std::string_view text) {
    if (text.size() <= kMaxCommitBytes) {
        return text.size();
    }
    std::size_t length = kMaxCommitBytes;
    while (length > kMaxCommitBytes - 3 && (static_cast<unsigned char>(text[length]) & 0xC0U) == 0x80U) {
        --length;
    }
    return length;
}

// Whether a modifier that would change the meaning of a forwarded BackSpace is held.
bool modifier_held(fcitx::KeyStates states) {
    return states.testAny(fcitx::KeyStates{fcitx::KeyState::Ctrl, fcitx::KeyState::Alt, fcitx::KeyState::Shift,
                                           fcitx::KeyState::Super});
}

KeyInput key_input(const fcitx::Key& key) {
    const auto states = key.states();
    return KeyInput{static_cast<std::uint32_t>(key.sym()), states.test(fcitx::KeyState::Ctrl),
                    states.test(fcitx::KeyState::Alt), states.test(fcitx::KeyState::Super),
                    fcitx::Key::keySymToUTF8(key.sym())};
}

}  // namespace

PuntoAddon::PuntoAddon(fcitx::Instance* instance) : instance_(instance) {
    // Before the first reloadConfig(): it flushes the pending commit and cancels a waiting undo.
    commitTimer_ = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + kCommitDelayUs, kTimerAccuracyUs,
        [this](fcitx::EventSourceTime*, std::uint64_t) {
            guarded([&] { flushPendingCommit(); });
            return true;
        });
    commitTimer_->setEnabled(false);
    undoTimer_ = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + kModifierReleaseDelayUs, kTimerAccuracyUs,
        [this](fcitx::EventSourceTime*, std::uint64_t) {
            guarded([&] { runWaitingUndo(); });
            return true;
        });
    undoTimer_->setEnabled(false);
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
        fcitx::EventType::InputContextFocusIn, fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event& event) {
            guarded([&] { onFocusIn(static_cast<fcitx::InputContextEvent&>(event).inputContext()); });
        }));
    watchers_.push_back(instance_->watchEvent(
        fcitx::EventType::InputContextFocusOut, fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event& event) {
            guarded([&] { onFocusOut(static_cast<fcitx::InputContextEvent&>(event).inputContext()); });
        }));
    for (const auto type :
         {fcitx::EventType::InputContextReset, fcitx::EventType::InputContextSwitchInputMethod}) {
        watchers_.push_back(instance_->watchEvent(type, fcitx::EventWatcherPhase::Default,
                                                  [this](fcitx::Event&) { guarded([&] { onReset(); }); }));
    }
    watchers_.push_back(instance_->watchEvent(
        fcitx::EventType::InputContextSurroundingTextUpdated, fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event& event) {
            guarded([&] { onReport(static_cast<fcitx::InputContextEvent&>(event).inputContext()); });
        }));
    watchers_.push_back(instance_->watchEvent(
        fcitx::EventType::InputContextCommitString, fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event& event) {
            guarded([&] {
                const auto& commit = static_cast<fcitx::CommitStringEvent&>(event);
                onCommit(commit.inputContext(), commit.text());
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
    programReport_.name.setValue(lastProgram_);
    programReport_.excluded.setValue(is_listed(*config_.excludedPrograms, lastProgram_));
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
    cancelUndo();
    selection_.end_undo();
    clearPrimary();
    heldCode_ = 0;
    // The BackSpaces of a started conversion have already been sent, so its text must follow.
    guarded([&] { flushPendingCommit(); });
    session_.reset();
    lastKeyText_.clear();
}

bool PuntoAddon::worksIn(const fcitx::InputContext* ic) const {
    return *config_.enabled && !is_listed(*config_.excludedPrograms, ic->program());
}

void PuntoAddon::onKeyBeforeInputMethod(fcitx::KeyEvent& event) {
    if (event.isRelease()) {
        onKeyRelease(event.rawKey());
        return;
    }
    lastProgram_ = event.inputContext()->program();
    // Own commits of the previous key were delivered when its event blocker ended, and timer commits
    // are delivered at once; anything still expected now was lost or changed (e.g. by a commit filter).
    ownCommits_.clear();
    if (!worksIn(event.inputContext())) {
        return;
    }
    lastKeyText_.clear();
    if (heldCode_ != 0 && event.rawKey().code() == heldCode_ &&
        event.rawKey().states().test(fcitx::KeyState::Repeat)) {
        consume(event);  // a held selection hotkey acts once
        return;
    }
    heldCode_ = 0;
    // A key pressed before the delayed commit gets the converted text in front of it.
    flushPendingCommit();
    const auto action = selectionAction(event.key());
    if (waitingUndo_ && action != waitingUndo_->action) {
        cancelUndo();
    }
    if (event.key().checkKeyList(*config_.convertKeys)) {
        consume(event);
        selection_.end_undo();
        convert(event.inputContext());
        return;
    }
    if (action) {
        consume(event);
        heldCode_ = event.rawKey().code();
        if (!waitingUndo_) {
            const auto states = event.rawKey().states();
            if (states.test(fcitx::KeyState::Alt) && !states.test(fcitx::KeyState::Ctrl)) {
                tapControl(event.inputContext());
            }
            runSelectionAction(event.inputContext(), *action, modifier_held(states));
        }
        return;
    }
    const auto input = key_input(event.key());
    selection_.key(input);
    if (outdates_primary(input)) {
        clearPrimary();
    }
}

void PuntoAddon::consume(fcitx::KeyEvent& event) {
    event.filterAndAccept();
    // Fcitx5 runs a hotkey made of modifiers only (e.g. AltTriggerKeys=Shift_L) when they are released and
    // no other key event reached its handler since their press. The consumed press never gets there, so an
    // event without a meaning does: a release, which input methods ignore, accepted from the start, so that
    // it is not forwarded to the application. It has the modifiers of the hotkey: they are still held.
    fcitx::KeyEvent other(event.inputContext(), fcitx::Key(FcitxKey_VoidSymbol, event.origKey().states()), true,
                          event.time());
    other.accept();
    instance_->postEvent(other);
}

void PuntoAddon::onKeyAfterInputMethod(fcitx::KeyEvent& event) {
    if (event.isRelease() || event.filtered() || !worksIn(event.inputContext())) {
        return;
    }
    const auto input = key_input(event.key());
    session_.key(input);
    lastKeyText_ = input.text;
}

void PuntoAddon::onCommit(const fcitx::InputContext* ic, const std::string& text) {
    if (!ownCommits_.empty() && ownCommits_.front() == text) {
        ownCommits_.pop_front();
        return;
    }
    if (!worksIn(ic)) {
        return;
    }
    if (!lastKeyText_.empty() && lastKeyText_ == text) {
        lastKeyText_.clear();  // the key's own character, committed by Fcitx5: already tracked
        return;
    }
    session_.commit(text);
    selection_.end_undo();
    clearPrimary();
}

void PuntoAddon::onFocusIn(const fcitx::InputContext* ic) {
    onFocusChange(ic);
    newReport_ = false;
}

void PuntoAddon::onFocusOut(fcitx::InputContext* ic) {
    if (ic == pendingField_.get()) {
        flushPendingCommit();
    }
    onFocusChange(ic);
    // The nameless context Fcitx5 passes through between two fields holds no text.
    if (auto report = heldReport(ic)) {
        outdatedReport_ = std::move(report);
    }
}

void PuntoAddon::onFocusChange(const fcitx::InputContext* ic) {
    onReset();
    selection_.focus();
    if (worksIn(ic)) {
        clearPrimary();
    }
}

void PuntoAddon::onReset() {
    if (converting_) {
        return;
    }
    session_.reset();
    lastKeyText_.clear();
    cancelUndo();
    selection_.end_undo();
}

void PuntoAddon::onReport(fcitx::InputContext* ic) {
    const auto report = heldReport(ic);
    if (!report || !ic->hasFocus()) {
        return;
    }
    newReport_ = true;
    passReport(*report);
}

void PuntoAddon::passReport(const Report& report) {
    // Fcitx5 may repeat the text of the previous field after this one got the focus.
    if (report.text.empty() || report != outdatedReport_) {
        selection_.report(!report.text.empty(), report.cursor != report.anchor);
    }
}

std::optional<PuntoAddon::Report> PuntoAddon::heldReport(fcitx::InputContext* ic) {
    const auto& held = ic->surroundingText();
    if (!ic->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) || !held.isValid()) {
        return std::nullopt;
    }
    return Report{held.text(), held.cursor(), held.anchor()};
}

std::optional<SelectionAction> PuntoAddon::selectionAction(const fcitx::Key& key) const {
    if (key.checkKeyList(*config_.convertSelectionKeys)) {
        return SelectionAction::Convert;
    }
    if (key.checkKeyList(*config_.invertCaseKeys)) {
        return SelectionAction::InvertCase;
    }
    if (key.checkKeyList(*config_.transliterateKeys)) {
        return SelectionAction::Transliterate;
    }
    if (key.checkKeyList(*config_.numberToWordsKeys)) {
        return SelectionAction::NumberToWords;
    }
    return std::nullopt;
}

FieldState PuntoAddon::fieldState(fcitx::InputContext* ic) {
    FieldState field;
    field.program = ic->program();
    field.password = ic->capabilityFlags().test(fcitx::CapabilityFlag::Password);
    auto report = heldReport(ic);
    // Until this field reports, Fcitx5 may still hold the text of the previous one. A different text is
    // a report that arrived before the focus; an empty one is taken for that too (a terminal).
    if (report && (newReport_ || report->text.empty() || report != outdatedReport_)) {
        passReport(*report);
        field.text = std::move(report->text);
        field.cursor = report->cursor;
        field.anchor = report->anchor;
    }
    if (auto* module = clipboard()) {
        field.primary = module->call<fcitx::IClipboard::primary>(ic);
    }
    return field;
}

fcitx::AddonInstance* PuntoAddon::clipboard() const {
    return instance_->addonManager().addon("clipboard");
}

void PuntoAddon::clearPrimary() {
    if (auto* module = clipboard()) {
        module->call<fcitx::IClipboard::setPrimary>("", "");
    }
}

void PuntoAddon::runSelectionAction(fcitx::InputContext* ic, SelectionAction action, bool modifierHeld) {
    const auto field = fieldState(ic);
    auto command = selection_.request(action, field, layout_of(instance_->inputMethod(ic)),
                                      std::localeconv()->decimal_point);
    if (!command) {
        return;
    }
    if (command->erase > 0) {
        waitingUndo_ = WaitingUndo{ic->watch(), action, std::move(*command)};
        if (!modifierHeld) {
            runWaitingUndo();
        }
        return;
    }
    commitText(ic, command->insert);
    // The selection is gone, although Fcitx5 holds the old report until the application sends a new one.
    outdatedReport_ = heldReport(ic);
    newReport_ = false;
    if (command->switch_to) {
        switchLayout(ic, *command->switch_to);
    }
    session_.reset();
    clearPrimary();
}

void PuntoAddon::tapControl(fcitx::InputContext* ic) {
    const fcitx::Key control(FcitxKey_Control_L, fcitx::KeyStates(), kControlCode);
    ic->forwardKey(control, false);
    ic->forwardKey(control, true);
}

void PuntoAddon::onKeyRelease(const fcitx::Key& key) {
    // The state of a release still has the released modifier itself.
    if (waitingUndo_ && !undoTimer_->isEnabled() &&
        !modifier_held(key.states().unset(fcitx::Key::keySymToStates(key.sym())))) {
        undoTimer_->setTime(fcitx::now(CLOCK_MONOTONIC) + kModifierReleaseDelayUs);
        undoTimer_->setOneShot();
    }
}

void PuntoAddon::runWaitingUndo() {
    undoTimer_->setEnabled(false);
    const auto undo = std::exchange(waitingUndo_, std::nullopt);
    auto* ic = undo ? undo->field.get() : nullptr;
    if (ic == nullptr) {
        return;
    }
    const auto& command = undo->command;
    replaceTyped(ic, command.erase, command.insert,
                 kCommitDelayUs + command.erase * kUndoDelayPerCharacterUs);
    if (command.switch_to) {
        switchLayout(ic, *command.switch_to);
    }
    session_.reset();
    clearPrimary();
}

void PuntoAddon::cancelUndo() {
    undoTimer_->setEnabled(false);
    waitingUndo_.reset();
}

void PuntoAddon::convert(fcitx::InputContext* ic) {
    const auto current = layout_of(instance_->inputMethod(ic));
    if (!current) {
        return;
    }
    const auto command = session_.convert(*current);
    if (command.erase > 0) {
        clearPrimary();
    }
    replaceTyped(ic, command.erase, command.insert, kCommitDelayUs);
    switchLayout(ic, command.switch_to);
}

void PuntoAddon::replaceTyped(fcitx::InputContext* ic, std::size_t erase, const std::string& insert,
                              std::uint64_t delayUs) {
    // BackSpace with its X11 keycode: XIM clients look keys up by keycode.
    const fcitx::Key backspace(FcitxKey_BackSpace, fcitx::KeyStates(), kBackSpaceCode);
    for (std::size_t i = 0; i < erase; ++i) {
        ic->forwardKey(backspace, false);
        ic->forwardKey(backspace, true);
    }
    if (!insert.empty()) {
        pendingField_ = ic->watch();
        pendingText_ = insert;
        commitTimer_->setTime(fcitx::now(CLOCK_MONOTONIC) + delayUs);
        commitTimer_->setOneShot();
    }
}

void PuntoAddon::switchLayout(fcitx::InputContext* ic, Layout layout) {
    // Clears the flag even if a Fcitx5 call throws, so the addon never stays deaf to resets.
    struct Guard {
        bool& flag;
        explicit Guard(bool& f) : flag(f) { flag = true; }
        ~Guard() { flag = false; }
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;
    } guard{converting_};
    instance_->setCurrentInputMethod(ic, layout == Layout::Us ? kUs : kRu, false);
}

void PuntoAddon::commitText(fcitx::InputContext* ic, const std::string& text) {
    for (std::string_view rest = text; !rest.empty();) {
        const std::string piece(rest.substr(0, piece_length(rest)));
        rest.remove_prefix(piece.size());
        ownCommits_.push_back(piece);
        ic->commitString(piece);
    }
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
    commitText(ic, text);
}

fcitx::AddonInstance* PuntoAddonFactory::create(fcitx::AddonManager* manager) {
    fcitx::registerDomain(FCITX_GETTEXT_DOMAIN, FCITX_INSTALL_LOCALEDIR);
    return new PuntoAddon(manager->instance());
}

}  // namespace punto::fcitx5

FCITX_ADDON_FACTORY(punto::fcitx5::PuntoAddonFactory)
