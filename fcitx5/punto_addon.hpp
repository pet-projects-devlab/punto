#pragma once

#include <punto/session.hpp>

#include <fcitx-config/configuration.h>
#include <fcitx-config/option.h>
#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/handlertable.h>
#include <fcitx-utils/key.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/event.h>
#include <fcitx/instance.h>

#include <fcitx-utils/event.h>
#include <fcitx-utils/trackableobject.h>
#include <fcitx/inputcontext.h>

#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace punto::fcitx5 {

FCITX_CONFIGURATION(PuntoConfig,
                    fcitx::Option<bool> enabled{this, "Enabled", "Enabled", true};
                    fcitx::KeyListOption convertKeys{this,
                                                     "ConvertKeys",
                                                     "Convert last word",
                                                     {fcitx::Key(FcitxKey_Pause)},
                                                     fcitx::KeyListConstrain(
                                                         {fcitx::KeyConstrainFlag::AllowModifierLess})};);

// The Punto module: converts the last typed word on the conversion hotkey and switches between the
// input methods `keyboard-us` and `keyboard-ru`.
class PuntoAddon : public fcitx::AddonInstance {
public:
    explicit PuntoAddon(fcitx::Instance* instance);

    const fcitx::Configuration* getConfig() const override { return &config_; }
    void setConfig(const fcitx::RawConfig& config) override;
    void reloadConfig() override;

private:
    // Makes a changed configuration effective: turned off, the addon finishes a started conversion and
    // forgets the tracked word.
    void applyConfig();
    void onKeyBeforeInputMethod(fcitx::KeyEvent& event);
    void onKeyAfterInputMethod(fcitx::KeyEvent& event);
    void convert(fcitx::InputContext* ic);
    void onCommit(const std::string& text);
    // Commits the converted text waiting for its timer, if any.
    void flushPendingCommit();

    fcitx::Instance* instance_;
    PuntoConfig config_;
    // One session for the focused field: it is reset on every focus change.
    Session session_;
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
    std::vector<std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>>> watchers_;
};

class PuntoAddonFactory : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance* create(fcitx::AddonManager* manager) override;
};

}  // namespace punto::fcitx5
