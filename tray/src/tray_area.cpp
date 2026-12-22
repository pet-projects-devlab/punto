#include "tray_area.hpp"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

#include <utility>

namespace punto::tray {

namespace {

const auto kService = QStringLiteral("org.kde.StatusNotifierWatcher");
const auto kPath = QStringLiteral("/StatusNotifierWatcher");

}  // namespace

TrayArea::TrayArea(QDBusConnection bus)
    : bus_(std::move(bus)), watcher_(kService, bus_, QDBusServiceWatcher::WatchForRegistration) {
    connect(&watcher_, &QDBusServiceWatcher::serviceRegistered, this, &TrayArea::check);
    bus_.connect(kService, kPath, kService, QStringLiteral("StatusNotifierHostRegistered"), this,
                 SLOT(check()));
}

void TrayArea::start() { check(); }

void TrayArea::check() {
    if (ready_) {
        return;
    }
    auto message = QDBusMessage::createMethodCall(
        kService, kPath, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    message.setAutoStartService(false);
    message << kService << QStringLiteral("IsStatusNotifierHostRegistered");
    auto* answer = new QDBusPendingCallWatcher(bus_.asyncCall(message), this);
    connect(answer, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* finished) {
        finished->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *finished;
        if (!ready_ && reply.isValid() && reply.value().variant().toBool()) {
            ready_ = true;
            emit ready();
        }
    });
}

}  // namespace punto::tray
