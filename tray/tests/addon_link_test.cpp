#include "addon_link.hpp"
#include "fakes.hpp"

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <optional>

using namespace punto::tray;
using namespace punto::tray::test;
using State = AddonLink::State;

namespace {

// An AddonLink with the last state it reported and a settings directory of its own.
struct Link {
    explicit Link(const QString& subdir = {})
        : confDir(dir.path() + subdir), link(QDBusConnection::sessionBus(), confDir) {
        QObject::connect(&link, &AddonLink::stateRead, &link, [this](State read) { state = read; });
    }

    bool reaches(State expected) {
        return wait_for([&] { return state == expected; });
    }

    // Saves the settings the way Fcitx5 does: a new file renamed over the old one.
    void saveConf() const {
        QFile file(confDir + QStringLiteral("/punto.conf.new"));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("Enabled=False\n");
        file.close();
        QFile::remove(confDir + QStringLiteral("/punto.conf"));
        REQUIRE(file.rename(confDir + QStringLiteral("/punto.conf")));
    }

    QTemporaryDir dir;
    QString confDir;
    AddonLink link;
    std::optional<State> state;
};

}  // namespace

TEST_CASE("Start turns Punto on") {
    FakeFcitx fcitx(QStringLiteral("False"));
    REQUIRE(fcitx.join());
    Link tray;
    tray.link.start();
    CHECK(tray.reaches(State::On));
    CHECK(fcitx.enabled().toStdString() == "True");
}

TEST_CASE("Start waits for Fcitx5") {
    FakeFcitx fcitx(QStringLiteral("False"));
    Link tray;
    tray.link.start();
    CHECK(tray.reaches(State::Unavailable));
    REQUIRE(fcitx.join());
    CHECK(tray.reaches(State::On));
    CHECK(fcitx.enabled().toStdString() == "True");
}

TEST_CASE("Fcitx5 restart keeps Punto off") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Link tray;
    tray.link.start();
    CHECK(tray.reaches(State::On));
    tray.link.setEnabled(false);
    CHECK(tray.reaches(State::Off));
    fcitx.leave();
    CHECK(tray.reaches(State::Unavailable));
    fcitx.calls.clear();
    REQUIRE(fcitx.join());
    CHECK(tray.reaches(State::Off));
    settle();
    CHECK(tray.state == State::Off);
    CHECK(fcitx.callsOf(QStringLiteral("SetConfig")).isEmpty());
}

TEST_CASE("Change made in the Fcitx5 settings is shown") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Link tray;
    tray.link.start();
    CHECK(tray.reaches(State::On));
    // Twice: the watch must survive the replaced file.
    for (const auto& [value, expected] :
         {std::pair{QStringLiteral("False"), State::Off}, std::pair{QStringLiteral("True"), State::On}}) {
        fcitx.setEnabled(value);
        tray.saveConf();
        CHECK(tray.reaches(expected));
    }
}

TEST_CASE("Failed turning on at start is repeated when Fcitx5 returns") {
    FakeFcitx fcitx(QStringLiteral("False"));
    REQUIRE(fcitx.join());
    fcitx.failSet = true;
    Link tray;
    tray.link.start();
    const auto writes = [&] { return fcitx.callsOf(QStringLiteral("SetConfig")).size(); };
    CHECK(wait_for([&] { return writes() == 1; }));
    settle();
    tray.link.refresh();
    settle();
    CHECK(writes() == 1);  // not again and again while Fcitx5 refuses
    CHECK(tray.state == State::Off);

    fcitx.leave();
    CHECK(tray.reaches(State::Unavailable));
    fcitx.failSet = false;
    SECTION("the start still turns Punto on") {
        REQUIRE(fcitx.join());
        CHECK(tray.reaches(State::On));
    }
    SECTION("unless the user has chosen the state since") {
        tray.link.setEnabled(false);
        REQUIRE(fcitx.join());
        CHECK(tray.reaches(State::Off));
        settle();
        CHECK(fcitx.enabled().toStdString() == "False");
    }
}

TEST_CASE("Late answer is ignored") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Link tray;
    tray.link.start();
    CHECK(tray.reaches(State::On));
    fcitx.calls.clear();
    fcitx.nextGetDelayMs = 300;
    tray.link.refresh();
    REQUIRE(wait_for([&] {
        return fcitx.callsOf(QStringLiteral("GetConfig"), FakeFcitx::addonUri()).size() == 1;
    }));

    SECTION("from before a change") {
        tray.link.setEnabled(false);
        CHECK(tray.reaches(State::Off));
        settle(500);
        CHECK(tray.state == State::Off);
    }
    SECTION("from an Fcitx5 that has gone") {
        fcitx.leave();
        CHECK(tray.reaches(State::Unavailable));
        settle(500);
        CHECK(tray.state == State::Unavailable);
    }
}

TEST_CASE("Settings directory created later is watched") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Link tray(QStringLiteral("/fcitx5/conf"));
    tray.link.start();
    CHECK(tray.reaches(State::On));
    // The first change ever saved creates the directory; the next one finds it.
    fcitx.setEnabled(QStringLiteral("False"));
    REQUIRE(QDir().mkpath(tray.confDir));
    tray.saveConf();
    CHECK(tray.reaches(State::Off));
    settle();
    fcitx.setEnabled(QStringLiteral("True"));
    tray.saveConf();
    CHECK(tray.reaches(State::On));
}
