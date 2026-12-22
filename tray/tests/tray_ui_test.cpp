#include "tray_ui.hpp"
#include "fakes.hpp"

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QElapsedTimer>
#include <QImage>
#include <QTemporaryDir>

using namespace punto::tray;
using namespace punto::tray::test;

namespace {

// The tray connected to the test bus, as the program builds it.
struct Tray {
    explicit Tray(Language language = Language::English)
        : link(QDBusConnection::sessionBus(), dir.path()), ui(link, language) {
        ui.showIcon();
        QObject::connect(&link, &AddonLink::finished, &link, [this] { finished = true; });
    }

    QAction& action(const char* name) {
        auto* found = ui.menu().findChild<QAction*>(QLatin1String(name));
        REQUIRE(found != nullptr);
        return *found;
    }
    void click() { emit ui.icon()->activated(QSystemTrayIcon::Trigger); }

    // The colour of the square, between the legs of the letter.
    bool coloured() const {
        const auto image = const_cast<TrayUi&>(ui).icon()->icon().pixmap(64, 64).toImage();
        return !image.isNull() && image.pixelColor(image.width() / 2, image.height() * 3 / 4).saturation() > 100;
    }
    QString tooltip() { return ui.icon()->toolTip(); }

    bool shows(bool on) {
        return wait_for([&] {
            return action("enabled").isEnabled() && action("enabled").isChecked() == on && coloured() == on &&
                   tooltip() == (on ? english.tooltipOn : english.tooltipOff);
        });
    }
    bool showsUnavailable() {
        return wait_for([&] {
            return !action("enabled").isEnabled() && !action("enabled").isChecked() &&
                   !action("settings").isEnabled() && action("quit").isEnabled() && !coloured() &&
                   tooltip() == english.tooltipUnavailable;
        });
    }

    std::vector<std::string> items() {
        std::vector<std::string> texts;
        for (const auto* item : ui.menu().actions()) {
            if (!item->isSeparator()) {
                texts.push_back(item->text().toStdString());
            }
        }
        return texts;
    }

    QTemporaryDir dir;
    AddonLink link;
    TrayUi ui;
    const Texts& english = texts(Language::English);
    bool finished = false;
};

const auto kSet = QStringLiteral("SetConfig");

}  // namespace

TEST_CASE("State from Fcitx5 is shown") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    CHECK(tray.shows(true));
    CHECK(tray.action("settings").isEnabled());
    fcitx.setEnabled(QStringLiteral("False"));
    emit tray.ui.menu().aboutToShow();  // opening the menu reads the state again
    CHECK(tray.shows(false));
    CHECK(tray.action("settings").isEnabled());
}

TEST_CASE("Menu item turns Punto off") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    REQUIRE(tray.shows(true));
    tray.action("enabled").trigger();
    CHECK(tray.shows(false));
    const auto changes = fcitx.callsOf(kSet);
    REQUIRE(changes.size() == 1);
    CHECK(changes[0].values == QVariantMap{{QStringLiteral("Enabled"), QStringLiteral("False")}});
}

TEST_CASE("Click on the icon toggles Punto") {
    FakeFcitx fcitx(QStringLiteral("False"));
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.refresh();
    REQUIRE(tray.shows(false));
    tray.click();
    CHECK(tray.shows(true));
    CHECK(fcitx.enabled().toStdString() == "True");
    tray.click();
    CHECK(tray.shows(false));
    CHECK(fcitx.enabled().toStdString() == "False");
    // Two clicks faster than the answers of Fcitx5: turned on and off again.
    fcitx.calls.clear();
    tray.click();
    tray.click();
    CHECK(wait_for([&] { return fcitx.callsOf(kSet).size() == 2; }));
    CHECK(tray.shows(false));
    CHECK(fcitx.enabled().toStdString() == "False");
}

TEST_CASE("Failed change shows the real state") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    REQUIRE(tray.shows(true));
    fcitx.failSet = true;
    tray.action("enabled").trigger();
    CHECK(tray.shows(true));
    CHECK(fcitx.callsOf(kSet).size() == 1);
}

TEST_CASE("Fcitx5 is not running") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Tray tray;
    CHECK(tray.showsUnavailable());  // before the first answer
    tray.link.start();
    CHECK(tray.shows(true));
    fcitx.leave();
    CHECK(tray.showsUnavailable());
    tray.click();
    settle();
    CHECK(fcitx.callsOf(kSet).isEmpty());
    REQUIRE(fcitx.join());
    CHECK(tray.shows(true));
    CHECK(tray.action("settings").isEnabled());
}

TEST_CASE("Punto addon is missing") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    REQUIRE(tray.shows(true));
    SECTION("the request is answered with an error") { fcitx.failGet = true; }
    SECTION("the addon has no option Enabled") { fcitx.config.remove(QStringLiteral("Enabled")); }
    tray.link.refresh();
    CHECK(tray.showsUnavailable());
}

TEST_CASE("Settings opens the Fcitx5 configuration") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    REQUIRE(tray.shows(true));
    tray.action("settings").trigger();
    settle();
    const auto requests = fcitx.callsOf(QStringLiteral("ConfigureAddon"));
    REQUIRE(requests.size() == 1);
    CHECK(requests[0].target.toStdString() == "punto");
}

TEST_CASE("Quit turns Punto off and exits") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    REQUIRE(tray.shows(true));
    tray.action("quit").trigger();
    CHECK(wait_for([&] { return tray.finished; }));
    CHECK(fcitx.enabled().toStdString() == "False");
}

TEST_CASE("Quit without Fcitx5 exits") {
    Tray tray;
    tray.link.start();
    tray.action("quit").trigger();
    CHECK(wait_for([&] { return tray.finished; }, 1000));
}

TEST_CASE("Quit does not wait for a stuck Fcitx5") {
    FakeFcitx fcitx;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    REQUIRE(tray.shows(true));
    fcitx.neverAnswer = true;
    QElapsedTimer elapsed;
    elapsed.start();
    tray.action("quit").trigger();
    tray.click();
    CHECK(wait_for([&] { return tray.finished; }, 6000));
    CHECK(elapsed.elapsed() > 1500);
    CHECK(elapsed.elapsed() < 4000);
    settle();
    CHECK(fcitx.callsOf(kSet).size() == 1);  // the click while quitting did not turn Punto on again
}

TEST_CASE("Russian system language") {
    Tray tray(language_for({QStringLiteral("ru-RU"), QStringLiteral("en-US")}));
    CHECK(tray.items() == std::vector<std::string>{"Включено", "Настройки…", "Выход"});
    CHECK(language_for({QStringLiteral("ru")}) == Language::Russian);
}

TEST_CASE("Other system language") {
    Tray tray(language_for({QStringLiteral("de-DE"), QStringLiteral("ru-RU")}));
    CHECK(tray.items() == std::vector<std::string>{"Enabled", "Settings…", "Quit"});
    CHECK(language_for({}) == Language::English);
}
