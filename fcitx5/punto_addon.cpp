#include "punto_addon.hpp"

#include <fcitx-config/iniparser.h>
#include <fcitx/addonmanager.h>

namespace punto::fcitx5 {

namespace {

constexpr const char* kConfigFile = "conf/punto.conf";

}  // namespace

PuntoAddon::PuntoAddon(fcitx::Instance* instance) : instance_(instance) {
    reloadConfig();
}

void PuntoAddon::setConfig(const fcitx::RawConfig& config) {
    config_.load(config, true);
    fcitx::safeSaveAsIni(config_, kConfigFile);
}

void PuntoAddon::reloadConfig() {
    fcitx::readAsIni(config_, kConfigFile);
}

fcitx::AddonInstance* PuntoAddonFactory::create(fcitx::AddonManager* manager) {
    return new PuntoAddon(manager->instance());
}

}  // namespace punto::fcitx5

FCITX_ADDON_FACTORY(punto::fcitx5::PuntoAddonFactory)
