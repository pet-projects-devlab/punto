#include "tray_ui.hpp"

#include "icon.hpp"
#include "program_title.hpp"

#include <QAction>

namespace punto::tray {

TrayUi::TrayUi(AddonLink& link, Language language)
    : link_(link), language_(language), texts_(texts(language)) {
    enabled_ = menu_.addAction(texts_.enabled);
    enabled_->setObjectName(QStringLiteral("enabled"));
    enabled_->setCheckable(true);
    exclude_ = menu_.addAction(QString());
    exclude_->setObjectName(QStringLiteral("exclude"));
    exclude_->setCheckable(true);
    settings_ = menu_.addAction(texts_.settings);
    settings_->setObjectName(QStringLiteral("settings"));
    menu_.addSeparator();
    auto* quit = menu_.addAction(texts_.quit);
    quit->setObjectName(QStringLiteral("quit"));

    connect(enabled_, &QAction::triggered, &link_, &AddonLink::setEnabled);
    connect(exclude_, &QAction::triggered, &link_,
            [this](bool checked) { link_.setExcluded(program_, checked); });
    connect(settings_, &QAction::triggered, &link_, &AddonLink::openSettings);
    connect(quit, &QAction::triggered, &link_, &AddonLink::turnOffAndFinish);
    connect(&menu_, &QMenu::aboutToShow, &link_, &AddonLink::refresh);
    connect(&link_, &AddonLink::stateRead, this, &TrayUi::show);
    connect(&link_, &AddonLink::programRead, this, &TrayUi::showProgram);
    show(state_);
    showProgram({}, false);
}

void TrayUi::showIcon() {
    icon_.emplace();
    icon_->setContextMenu(&menu_);
    connect(&*icon_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            toggle();
        }
    });
    updateIcon();
    icon_->show();
}

void TrayUi::show(AddonLink::State state) {
    state_ = state;
    const bool available = state != AddonLink::State::Unavailable;
    enabled_->setEnabled(available);
    // Also when the state is unchanged: the action flips its own check mark on a click.
    enabled_->setChecked(state == AddonLink::State::On);
    settings_->setEnabled(available);
    updateIcon();
}

void TrayUi::showProgram(const QString& name, bool excluded) {
    program_ = name;
    const bool known = !name.isEmpty();
    // A single `&` would mark a shortcut.
    const auto title = known ? program_title(name, language_).replace(QStringLiteral("&"), QStringLiteral("&&"))
                             : QString();
    exclude_->setText(known ? texts_.exclude.arg(title) : texts_.excludeUnknown);
    exclude_->setEnabled(known);
    exclude_->setChecked(known && excluded);
}

void TrayUi::updateIcon() {
    if (!icon_) {
        return;
    }
    icon_->setIcon(tray_icon(state_ == AddonLink::State::On));
    switch (state_) {
        case AddonLink::State::On:
            icon_->setToolTip(texts_.tooltipOn);
            break;
        case AddonLink::State::Off:
            icon_->setToolTip(texts_.tooltipOff);
            break;
        case AddonLink::State::Unavailable:
            icon_->setToolTip(texts_.tooltipUnavailable);
            break;
    }
}

void TrayUi::toggle() {
    // Like the menu item: does nothing while unavailable, and a second click before the answer of Fcitx5
    // goes back, because the action flips its check mark at once.
    enabled_->trigger();
}

}  // namespace punto::tray
