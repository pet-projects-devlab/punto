#include "addon_link.hpp"
#include "texts.hpp"
#include "tray_area.hpp"
#include "tray_ui.hpp"

#include <QApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QLocale>
#include <QSessionManager>
#include <QStandardPaths>

#include <cstdio>

int main(int argc, char** argv) {
    using namespace punto::tray;

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("punto"));
    QApplication::setDesktopFileName(QStringLiteral("punto"));
    QApplication::setQuitOnLastWindowClosed(false);
    // The login entry starts the program; a restored session must not start it a second time.
    const auto neverRestart = [](QSessionManager& session) {
        session.setRestartHint(QSessionManager::RestartNever);
    };
    QObject::connect(&app, &QGuiApplication::commitDataRequest, &app, neverRestart, Qt::DirectConnection);
    QObject::connect(&app, &QGuiApplication::saveStateRequest, &app, neverRestart, Qt::DirectConnection);

    const auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        std::fputs("punto: no D-Bus session bus\n", stderr);
        return 1;
    }
    // One program per session: the holder of this name.
    const auto name = bus.interface()->registerService(QStringLiteral("org.punto.Tray"),
                                                       QDBusConnectionInterface::DontQueueService,
                                                       QDBusConnectionInterface::DontAllowReplacement);
    if (!name.isValid()) {
        std::fprintf(stderr, "punto: %s\n", qPrintable(name.error().message()));
        return 1;
    }
    if (name.value() != QDBusConnectionInterface::ServiceRegistered) {
        return 0;
    }

    AddonLink link(bus, QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
                            QStringLiteral("/fcitx5/conf"));
    TrayUi ui(link, language_for(QLocale::system().uiLanguages()));
    TrayArea area(bus);
    QObject::connect(&area, &TrayArea::ready, &ui, &TrayUi::showIcon);
    QObject::connect(&link, &AddonLink::finished, &app, &QCoreApplication::quit);
    link.start();
    area.start();
    return QApplication::exec();
}
