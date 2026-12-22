#include "addon_link.hpp"

#include <utility>

namespace punto::tray {

AddonLink::AddonLink(QDBusConnection bus, QString confDir) : bus_(std::move(bus)), confDir_(std::move(confDir)) {}

void AddonLink::start() {}
void AddonLink::refresh() {}
void AddonLink::setEnabled(bool) {}

}  // namespace punto::tray
