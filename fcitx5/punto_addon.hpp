#pragma once

#include <punto/controller.hpp>
#include <punto/layout.hpp>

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
#include <fcitx/inputcontext.h>

#include <chrono>
#include <cstddef>
#include <functional>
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

// What the controller asks of Fcitx5. A field is an input context, named by its UUID; one that is gone gets
// nothing and has no facts.
class FcitxPort : public Port {
public:
    // `expired` is called when a timer started by the controller ends.
    FcitxPort(fcitx::Instance* instance, std::function<void(Timer)> expired);

    static FieldId fieldId(const fcitx::InputContext* ic);

    void commit(const FieldId& field, const std::string& text) override;
    void erase(const FieldId& field, std::size_t count) override;
    void tap_control(const FieldId& field) override;
    void switch_layout(const FieldId& field, Layout layout) override;
    void start_timer(Timer timer, std::chrono::microseconds delay) override;
    void stop_timer(Timer timer) override;
    void clear_primary() override;
    bool exists(const FieldId& field) override;
    std::string program(const FieldId& field) override;
    bool password(const FieldId& field) override;
    // The text Fcitx5 holds for the field; it may be left from the previous one.
    std::optional<Report> report(const FieldId& field) override;
    std::string primary(const FieldId& field) override;
    std::optional<Layout> layout(const FieldId& field) override;
    std::string decimal_separator() override;

private:
    fcitx::InputContext* find(const FieldId& field) const;
    // The Fcitx5 clipboard module; nullptr when it is not loaded.
    fcitx::AddonInstance* clipboard() const;
    fcitx::EventSourceTime& source(Timer timer) const;

    fcitx::Instance* instance_;
    std::unique_ptr<fcitx::EventSourceTime> commitTimer_;
    std::unique_ptr<fcitx::EventSourceTime> undoTimer_;
};

// The Punto module: passes the events of Fcitx5 to the controller, which converts the last typed word or
// changes the selected text on a hotkey and switches between the input methods `keyboard-us` and
// `keyboard-ru`.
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
    // Passes a changed configuration to the controller.
    void applyConfig();
    void onKeyBeforeInputMethod(fcitx::KeyEvent& event);
    void onKeyAfterInputMethod(fcitx::KeyEvent& event);
    // Consumes the press of a hotkey, so that neither the application nor the input method gets it.
    void consume(fcitx::KeyEvent& event);
    // The hotkey `key` is assigned to, the one of the last word first.
    std::optional<Hotkey> hotkey(const fcitx::Key& key) const;

    fcitx::Instance* instance_;
    PuntoConfig config_;
    // What getSubConfig() returned last.
    mutable ProgramConfig programReport_;
    FcitxPort port_;
    Controller controller_;
    std::vector<std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>>> watchers_;
};

class PuntoAddonFactory : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance* create(fcitx::AddonManager* manager) override;
};

}  // namespace punto::fcitx5
