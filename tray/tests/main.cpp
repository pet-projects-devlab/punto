#include <catch2/catch_session.hpp>

#include <QApplication>
#include <QTemporaryDir>

// Runs all cases inside one QApplication, without a display and away from the user's
// configuration and application menu.
int main(int argc, char** argv) {
    const QTemporaryDir configHome;
    if (!configHome.isValid()) {
        return 1;
    }
    qputenv("XDG_CONFIG_HOME", configHome.path().toUtf8());
    qputenv("XDG_DATA_HOME", configHome.path().toUtf8());
    qputenv("XDG_DATA_DIRS", configHome.path().toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    int qtArgc = 1;
    const QApplication app(qtArgc, argv);
    QApplication::setQuitOnLastWindowClosed(false);
    return Catch::Session().run(argc, argv);
}
