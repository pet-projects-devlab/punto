#include "tray_ui.hpp"

#include <QAction>

namespace punto::tray {

TrayUi::TrayUi(AddonLink& link, Language language) : link_(link), texts_(texts(language)) {
    for (const char* name : {"enabled", "settings", "quit"}) {
        menu_.addAction(QString())->setObjectName(QLatin1String(name));
    }
}

void TrayUi::showIcon() { icon_.emplace(); }
void TrayUi::show(AddonLink::State) {}
void TrayUi::updateIcon() {}
void TrayUi::toggle() {}

}  // namespace punto::tray
