#pragma once

#include "addon_link.hpp"
#include "texts.hpp"

#include <QMenu>
#include <QObject>
#include <QString>
#include <QSystemTrayIcon>

#include <optional>

class QAction;

namespace punto::tray {

// The tray icon and its menu: shows the state the addon link reports and passes the user's choices to it.
class TrayUi : public QObject {
    Q_OBJECT

public:
    TrayUi(AddonLink& link, Language language);

    // Creates the icon. Only once the desktop has a tray area: Qt asks for it once per process.
    void showIcon();

    // The actions have the object names `enabled`, `exclude`, `settings` and `quit`.
    QMenu& menu() { return menu_; }
    // Null before showIcon().
    QSystemTrayIcon* icon() { return icon_ ? &*icon_ : nullptr; }

private:
    void show(AddonLink::State state);
    // Offers the last used program; an empty name when it is not known.
    void showProgram(const QString& name, bool excluded);
    void updateIcon();
    void toggle();

    AddonLink& link_;
    const Language language_;
    const Texts& texts_;
    AddonLink::State state_ = AddonLink::State::Unavailable;
    // The program the item `exclude` names.
    QString program_;
    QMenu menu_;
    QAction* enabled_ = nullptr;
    QAction* exclude_ = nullptr;
    QAction* settings_ = nullptr;
    std::optional<QSystemTrayIcon> icon_;
};

}  // namespace punto::tray
