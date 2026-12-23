#pragma once

#include <punto/layout.hpp>
#include <punto/selection.hpp>
#include <punto/session.hpp>

#include <fcitx-config/configuration.h>
#include <fcitx-config/option.h>
#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/handlertable.h>
#include <fcitx-utils/i18n.h>
#include <fcitx-utils/key.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/event.h>
#include <fcitx/instance.h>

#include <fcitx-utils/event.h>
#include <fcitx-utils/trackableobject.h>
#include <fcitx/inputcontext.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace punto::fcitx5 {

// The labels are translated when the object is created: the text domain must be registered before.
FCITX_CONFIGURATION(PuntoConfig,
                    fcitx::Option<bool> enabled{this, "Enabled", _("Enabled"), true};
                    fcitx::KeyListOption convertKeys{this,
                                                     "ConvertKeys",
                                                     _("Convert last word"),
                                                     {fcitx::Key(FcitxKey_Pause)},
                                                     fcitx::KeyListConstrain(
                                                         {fcitx::KeyConstrainFlag::AllowModifierLess})};
                    fcitx::KeyListOption convertSelectionKeys{
                        this,
                        "ConvertSelectionKeys",
                        _("Convert selection"),
                        {fcitx::Key(FcitxKey_Pause, fcitx::KeyState::Shift)},
                        fcitx::KeyListConstrain({fcitx::KeyConstrainFlag::AllowModifierLess})};
                    fcitx::KeyListOption invertCaseKeys{
                        this,
                        "InvertCaseKeys",
                        _("Change case of selection"),
                        {fcitx::Key(FcitxKey_Pause, fcitx::KeyState::Alt)},
                        fcitx::KeyListConstrain({fcitx::KeyConstrainFlag::AllowModifierLess})};
                    // Ctrl+Pause usually arrives as Ctrl+Break.
                    fcitx::KeyListOption transliterateKeys{
                        this,
                        "TransliterateKeys",
                        _("Transliterate selection"),
                        {fcitx::Key(FcitxKey_Pause, fcitx::KeyState::Ctrl),
                         fcitx::Key(FcitxKey_Break, fcitx::KeyState::Ctrl)},
                        fcitx::KeyListConstrain({fcitx::KeyConstrainFlag::AllowModifierLess})};
                    fcitx::KeyListOption numberToWordsKeys{
                        this,
                        "NumberToWordsKeys",
                        _("Number to words"),
                        {fcitx::Key(FcitxKey_Pause, fcitx::KeyState::Ctrl_Shift),
                         fcitx::Key(FcitxKey_Break, fcitx::KeyState::Ctrl_Shift)},
                        fcitx::KeyListConstrain({fcitx::KeyConstrainFlag::AllowModifierLess})};
                    fcitx::Option<std::vector<std::string>> excludedPrograms{
                        this, "ExcludedPrograms", _("Do not work in these programs")};);

// The last used program, for the tray: never saved and not in the settings window.
FCITX_CONFIGURATION(ProgramConfig, fcitx::Option<std::string> name{this, "Name", "Name"};
                    fcitx::Option<bool> excluded{this, "Excluded", "Excluded", false};);

// The Punto module: converts the last typed word or changes the selected text on a hotkey and switches
// between the input methods `keyboard-us` and `keyboard-ru`.
class PuntoAddon : public fcitx::AddonInstance {
public:
    explicit PuntoAddon(fcitx::Instance* instance);

    const fcitx::Configuration* getConfig() const override { return &config_; }
    void setConfig(const fcitx::RawConfig& config) override;
    void reloadConfig() override;
    // The path `program`: the last used program and whether it is excluded. Setting it excludes the named
    // program or ends that.
    const fcitx::Configuration* getSubConfig(const std::string& path) const override;
    void setSubConfig(const std::string& path, const fcitx::RawConfig& config) override;

private:
    // Makes a changed configuration effective: finishes a started conversion and forgets the tracked word.
    void applyConfig();
    // Whether Punto works in the field `ic`: it is on and the program of the field is not excluded. The one
    // check of all event handlers.
    bool worksIn(const fcitx::InputContext* ic) const;
    void onKeyBeforeInputMethod(fcitx::KeyEvent& event);
    void onKeyAfterInputMethod(fcitx::KeyEvent& event);
    // Consumes the press of a hotkey, so that neither the application nor the input method gets it.
    void consume(fcitx::KeyEvent& event);
    void convert(fcitx::InputContext* ic);
    void onCommit(const fcitx::InputContext* ic, const std::string& text);
    void onFocusIn(const fcitx::InputContext* ic);
    void onFocusOut(fcitx::InputContext* ic);
    // What both focus events have in common.
    void onFocusChange(const fcitx::InputContext* ic);
    // The field was reset or its layout switched by someone else.
    void onReset();
    // The field reported its text.
    void onReport(fcitx::InputContext* ic);

    // The selection action whose hotkey is `key`.
    std::optional<SelectionAction> selectionAction(const fcitx::Key& key) const;
    void runSelectionAction(fcitx::InputContext* ic, SelectionAction action, bool modifierHeld);
    // Presses and releases Control in the application, so that it does not open its menu for the lone Alt.
    void tapControl(fcitx::InputContext* ic);
    // An undo waits until the modifiers of its hotkey are released.
    void onKeyRelease(const fcitx::Key& key);
    void runWaitingUndo();
    void cancelUndo();
    // Erases `erase` characters left of the cursor and commits `insert` after `delayUs`.
    void replaceTyped(fcitx::InputContext* ic, std::size_t erase, const std::string& insert,
                      std::uint64_t delayUs);
    // What is known about the field `ic` now.
    FieldState fieldState(fcitx::InputContext* ic);

    // The Fcitx5 clipboard module; nullptr when it is not loaded.
    fcitx::AddonInstance* clipboard() const;
    // Clears the clipboard module's copy of the primary selection, so that only a newer one is used.
    void clearPrimary();

    // Commits `text` in pieces the application accepts and remembers them as own commits.
    void commitText(fcitx::InputContext* ic, const std::string& text);
    void switchLayout(fcitx::InputContext* ic, Layout layout);
    // Commits the text waiting for its timer, if any.
    void flushPendingCommit();

    fcitx::Instance* instance_;
    PuntoConfig config_;
    // Name of the program that received the latest key press; empty when it has none.
    std::string lastProgram_;
    // What getSubConfig() returned last.
    mutable ProgramConfig programReport_;
    // One session for the focused field: it is reset on every focus change.
    Session session_;
    Selection selection_;
    // Keycode of the selection hotkey pressed last, while only its repeated presses follow; 0 otherwise.
    int heldCode_ = 0;
    // A text reported by a field, positions in characters.
    struct Report {
        std::string text;
        unsigned int cursor = 0;
        unsigned int anchor = 0;
        bool operator==(const Report&) const = default;
    };
    // The text Fcitx5 holds for `ic`; it may be left from the previous field.
    static std::optional<Report> heldReport(fcitx::InputContext* ic);
    // Tells `selection_` what the field reported, unless it may be the outdated text.
    void passReport(const Report& report);
    // An outdated text that Fcitx5 may still hold: of the field that lost the focus last, or from before
    // the last replacement; and whether a report arrived since then.
    std::optional<Report> outdatedReport_;
    bool newReport_ = false;
    // Set while the addon switches the input method itself, so that switch does not reset the session.
    bool converting_ = false;
    // Texts the addon committed whose CommitString events have not arrived yet; frontends may deliver
    // them after the key event.
    std::deque<std::string> ownCommits_;
    // Text of the last key tracked at PostInputMethod: Fcitx5 may then commit the same character itself
    // (layout differs from the system one), which must not be tracked again.
    std::string lastKeyText_;
    // The delayed commit: its timer, field and text.
    std::unique_ptr<fcitx::EventSourceTime> commitTimer_;
    fcitx::TrackableObjectReference<fcitx::InputContext> pendingField_;
    std::string pendingText_;
    // The undo waiting for the release of the modifiers: its field, action and command, and the timer
    // that starts it after the release.
    struct WaitingUndo {
        fcitx::TrackableObjectReference<fcitx::InputContext> field;
        SelectionAction action;
        SelectionCommand command;
    };
    std::optional<WaitingUndo> waitingUndo_;
    std::unique_ptr<fcitx::EventSourceTime> undoTimer_;
    std::vector<std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>>> watchers_;
};

class PuntoAddonFactory : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance* create(fcitx::AddonManager* manager) override;
};

}  // namespace punto::fcitx5
