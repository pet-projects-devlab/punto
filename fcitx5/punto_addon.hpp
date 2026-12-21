#pragma once

#include <fcitx-config/configuration.h>
#include <fcitx-config/option.h>
#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/key.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/instance.h>

namespace punto::fcitx5 {

FCITX_CONFIGURATION(PuntoConfig,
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
    fcitx::Instance* instance_;
    PuntoConfig config_;
};

class PuntoAddonFactory : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance* create(fcitx::AddonManager* manager) override;
};

}  // namespace punto::fcitx5
