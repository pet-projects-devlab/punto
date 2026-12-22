#include "tray_area.hpp"

#include <utility>

namespace punto::tray {

TrayArea::TrayArea(QDBusConnection bus) : bus_(std::move(bus)) {}
void TrayArea::start() {}
void TrayArea::check() {}

}  // namespace punto::tray
