// The built program `punto` as a child process on the test bus.

#include "fakes.hpp"
#include "tray_ui.hpp"

#include <catch2/catch_test_macros.hpp>

#include <QDBusConnectionInterface>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>

using namespace punto::tray;
using namespace punto::tray::test;

namespace {

const auto kTrayName = QStringLiteral("org.punto.Tray");

bool tray_runs() { return QDBusConnection::sessionBus().interface()->isServiceRegistered(kTrayName); }

// One process of the program; ended with SIGTERM, and the bus name is free again afterwards.
class Program {
public:
    Program() {
        process_.setProcessChannelMode(QProcess::ForwardedChannels);
        process_.start(QStringLiteral(PUNTO_PROGRAM), QStringList());
    }
    ~Program() {
        process_.terminate();
        process_.waitForFinished(3000);
        wait_for([] { return !tray_runs(); });
    }
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    bool isRunning() const { return process_.state() == QProcess::Running; }
    bool ends() {
        return wait_for([&] { return process_.state() == QProcess::NotRunning; });
    }
    bool endedWith(int code) const {
        return process_.exitStatus() == QProcess::NormalExit && process_.exitCode() == code;
    }

private:
    QProcess process_;
};

}  // namespace

TEST_CASE("Second start exits") {
    FakeFcitx fcitx(QStringLiteral("False"));
    REQUIRE(fcitx.join());
    Program first;
    REQUIRE(wait_for([&] { return fcitx.enabled() == QStringLiteral("True"); }));
    CHECK(tray_runs());
    fcitx.setEnabled(QStringLiteral("False"));
    fcitx.calls.clear();

    Program second;
    CHECK(second.ends());
    CHECK(second.endedWith(0));
    CHECK(first.isRunning());
    CHECK(fcitx.enabled().toStdString() == "False");
    CHECK(fcitx.callsOf(QStringLiteral("SetConfig")).isEmpty());
}

TEST_CASE("Tray never starts Fcitx5") {
    const auto marker = QStringLiteral(PUNTO_FCITX_STARTED);
    QFile::remove(marker);
    {
        Program program;
        REQUIRE(wait_for(tray_runs));
        settle(1000);
        CHECK(program.isRunning());
    }
    {
        const QTemporaryDir dir;
        AddonLink link(QDBusConnection::sessionBus(), dir.path());
        TrayUi ui(link, Language::English);
        bool finished = false;
        QObject::connect(&link, &AddonLink::finished, &link, [&] { finished = true; });
        ui.showIcon();
        link.start();
        settle();
        emit ui.icon()->activated(QSystemTrayIcon::Trigger);
        ui.menu().findChild<QAction*>(QStringLiteral("quit"))->trigger();
        CHECK(wait_for([&] { return finished; }));
        settle();
    }
    CHECK_FALSE(QFile::exists(marker));

    // The trap itself works: starting Fcitx5 by D-Bus leaves the marker.
    QDBusConnection::sessionBus().interface()->asyncCall(QStringLiteral("StartServiceByName"),
                                                         QStringLiteral("org.fcitx.Fcitx5"), 0U);
    CHECK(wait_for([&] { return QFile::exists(marker); }));
    QFile::remove(marker);
}
