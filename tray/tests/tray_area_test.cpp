#include "tray_area.hpp"
#include "fakes.hpp"

#include <catch2/catch_test_macros.hpp>

#include <optional>

using namespace punto::tray;
using namespace punto::tray::test;

TEST_CASE("Icon waits for the tray area") {
    int readyCount = 0;
    TrayArea area(QDBusConnection::sessionBus());
    QObject::connect(&area, &TrayArea::ready, &area, [&] { ++readyCount; });
    std::optional<FakeTrayWatcher> watcher;

    SECTION("the tray area appears later") {
        area.start();
        settle();
        CHECK(readyCount == 0);
        watcher.emplace(true);
        REQUIRE(watcher->join());
    }
    SECTION("the watcher runs before its first host") {
        watcher.emplace(false);
        REQUIRE(watcher->join());
        area.start();
        settle();
        CHECK(readyCount == 0);
        watcher->registerHost();
    }
    SECTION("the tray area is there from the start") {
        watcher.emplace(true);
        REQUIRE(watcher->join());
        area.start();
    }
    CHECK(wait_for([&] { return readyCount > 0; }));
    watcher->registerHost();
    settle();
    CHECK(readyCount == 1);
}
