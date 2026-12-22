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

    // The item for the last used program has this text and check mark.
    bool offers(const std::string& text, bool checked) {
        return wait_for([&] {
            const auto& item = action("exclude");
            return item.isEnabled() && item.isChecked() == checked && item.text().toStdString() == text;
        });
    }
    // The item for the last used program names none and cannot be chosen.
    bool offersNothing() {
        return wait_for([&] {
            const auto& item = action("exclude");
            return !item.isEnabled() && !item.isChecked() && item.text() == english.excludeUnknown;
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
const auto kKate = QStringLiteral("org.kde.kate");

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

TEST_CASE("Menu names the last used program") {
    const AppMenu menu;
    REQUIRE(menu.add(kKate, "[Desktop Entry]\nName=Kate\n"));
    FakeFcitx fcitx;
    fcitx.program = kKate;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    CHECK(tray.offers("Do not work in Kate", false));
    fcitx.excluded = true;
    emit tray.ui.menu().aboutToShow();
    CHECK(tray.offers("Do not work in Kate", true));
}

TEST_CASE("Program is excluded from the menu") {
    FakeFcitx fcitx(QStringLiteral("False"));
    fcitx.program = kKate;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.refresh();
    REQUIRE(tray.offers("Do not work in kate", false));
    tray.action("exclude").trigger();
    settle();
    CHECK(tray.offers("Do not work in kate", true));
    CHECK(fcitx.excluded);
    const auto changes = fcitx.callsOf(kSet);
    REQUIRE(changes.size() == 1);
    CHECK(changes[0].target.toStdString() == FakeFcitx::programUri().toStdString());
    CHECK(changes[0].values ==
          QVariantMap{{QStringLiteral("Name"), kKate}, {QStringLiteral("Excluded"), QStringLiteral("True")}});
    CHECK(tray.shows(false));
}

TEST_CASE("Exclusion is ended from the menu") {
    FakeFcitx fcitx;
    fcitx.program = kKate;
    fcitx.excluded = true;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    REQUIRE(tray.offers("Do not work in kate", true));
    tray.action("exclude").trigger();
    settle();
    CHECK(tray.offers("Do not work in kate", false));
    const auto changes = fcitx.callsOf(kSet);
    REQUIRE(changes.size() == 1);
    CHECK(changes[0].values ==
          QVariantMap{{QStringLiteral("Name"), kKate}, {QStringLiteral("Excluded"), QStringLiteral("False")}});
}

TEST_CASE("Failed exception change shows the real state") {
    FakeFcitx fcitx;
    fcitx.program = kKate;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    REQUIRE(tray.offers("Do not work in kate", false));
    // An answer from before the change arrives after it with an outdated state.
    fcitx.calls.clear();
    fcitx.excluded = true;
    fcitx.nextProgramDelayMs = 300;
    tray.link.refresh();
    REQUIRE(wait_for([&] { return fcitx.callsOf(QStringLiteral("GetConfig")).size() == 2; }));
    fcitx.excluded = false;
    fcitx.failSet = true;
    tray.action("exclude").trigger();
    settle(500);
    CHECK(fcitx.callsOf(kSet).size() == 1);
    CHECK(tray.offers("Do not work in kate", false));
}

TEST_CASE("Choice applies to the program shown") {
    FakeFcitx fcitx;
    fcitx.program = kKate;
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    REQUIRE(tray.offers("Do not work in kate", false));
    fcitx.program = QStringLiteral("firefox");
    tray.action("exclude").trigger();
    CHECK(tray.offers("Do not work in firefox", false));
    const auto changes = fcitx.callsOf(kSet);
    REQUIRE(changes.size() == 1);
    CHECK(changes[0].values.value(QStringLiteral("Name")).toString().toStdString() == kKate.toStdString());
}

TEST_CASE("Last program is unknown") {
    FakeFcitx fcitx;
    fcitx.program = kKate;
    REQUIRE(fcitx.join());
    Tray tray;
    CHECK(tray.offersNothing());  // before the first answer
    tray.link.start();
    REQUIRE(tray.offers("Do not work in kate", false));
    SECTION("an empty name") {
        fcitx.program.clear();
        tray.link.refresh();
    }
    SECTION("an error, as from an older addon") {
        fcitx.failProgram = true;
        tray.link.refresh();
    }
    SECTION("Fcitx5 stops, also with an answer on its way") {
        fcitx.calls.clear();
        fcitx.nextProgramDelayMs = 300;
        tray.link.refresh();
        REQUIRE(wait_for([&] { return fcitx.callsOf(QStringLiteral("GetConfig")).size() == 2; }));
        fcitx.leave();
        settle(500);
    }
    CHECK(tray.offersNothing());
}

TEST_CASE("Ampersand in a program name") {
    const AppMenu menu;
    REQUIRE(menu.add(QStringLiteral("replacer"), "[Desktop Entry]\nName=Search & Replace %1\n"));
    FakeFcitx fcitx;
    fcitx.program = QStringLiteral("replacer");
    REQUIRE(fcitx.join());
    Tray tray;
    tray.link.start();
    // A menu shows `&&` as `&`.
    CHECK(tray.offers("Do not work in Search && Replace %1", false));
}

TEST_CASE("Russian system language") {
    FakeFcitx fcitx;
    fcitx.program = QStringLiteral("kate");
    REQUIRE(fcitx.join());
    Tray tray(language_for({QStringLiteral("ru-RU"), QStringLiteral("en-US")}));
    CHECK(tray.items() ==
          std::vector<std::string>{"Включено", "Не работать в последней программе", "Настройки…", "Выход"});
    tray.link.start();
    CHECK(tray.offers("Не работать в kate", false));
    CHECK(tray.items() == std::vector<std::string>{"Включено", "Не работать в kate", "Настройки…", "Выход"});
    CHECK(language_for({QStringLiteral("ru")}) == Language::Russian);
}

TEST_CASE("Other system language") {
    FakeFcitx fcitx;
    fcitx.program = QStringLiteral("kate");
    REQUIRE(fcitx.join());
    Tray tray(language_for({QStringLiteral("de-DE"), QStringLiteral("ru-RU")}));
    tray.link.start();
    CHECK(tray.offers("Do not work in kate", false));
    CHECK(tray.items() == std::vector<std::string>{"Enabled", "Do not work in kate", "Settings…", "Quit"});
    CHECK(language_for({}) == Language::English);
}
