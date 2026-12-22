// The test bench itself: the fake Fcitx5 answers over the private bus, and that bus could start Fcitx5.

#include "fakes.hpp"

#include <catch2/catch_test_macros.hpp>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusPendingCall>
#include <QDBusReply>

using namespace punto::tray::test;

TEST_CASE("Fakes work") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());

    auto request = QDBusMessage::createMethodCall(
        QStringLiteral("org.fcitx.Fcitx5"), QStringLiteral("/controller"),
        QStringLiteral("org.fcitx.Fcitx.Controller1"), QStringLiteral("GetConfig"));
    request << QStringLiteral("fcitx://config/addon/punto");
    const auto call = QDBusConnection::sessionBus().asyncCall(request);
    REQUIRE(wait_for([&] { return call.isFinished(); }));
    const auto answer = call.reply();
    CHECK(answer.signature().toStdString() == "va(sa(sssva{sv}))");
    const auto values = qdbus_cast<QVariantMap>(
        answer.arguments().value(0).value<QDBusVariant>().variant().value<QDBusArgument>());
    CHECK(values.value(QStringLiteral("Enabled")).toString().toStdString() == "True");

    const QDBusReply<QStringList> activatable =
        QDBusConnection::sessionBus().interface()->activatableServiceNames();
    CHECK(activatable.value().contains(QStringLiteral("org.fcitx.Fcitx5")));
}
