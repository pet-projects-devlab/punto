#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusServiceWatcher>
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

namespace punto::tray {

// The Punto addon inside Fcitx5, reached through the D-Bus interface Fcitx5 has for its settings. Keeps no
// state of its own and never causes Fcitx5 to start: started by D-Bus it would run outside KWin.
class AddonLink : public QObject {
    Q_OBJECT

public:
    enum class State { Unavailable, Off, On };

    // `confDir` is the directory where Fcitx5 saves the settings of its addons.
    AddonLink(QDBusConnection bus, QString confDir);

    // Reads the state and turns Punto on once, as soon as the addon is available. A failed attempt is
    // repeated when Fcitx5 appears again.
    void start();
    void refresh();
    void setEnabled(bool on);
    // Excludes `program` or ends that.
    void setExcluded(const QString& program, bool excluded);
    // Asks Fcitx5 to open its configuration for the addon.
    void openSettings();
    // Turns Punto off for Quit; finished() comes on any answer, after 2 s at the latest. The state cannot be
    // changed any more.
    void turnOffAndFinish();

signals:
    // Sent after every read, also when nothing changed.
    void stateRead(punto::tray::AddonLink::State state);
    // The last used program, sent after every read; an empty name when it is not known.
    void programRead(const QString& name, bool excluded);
    void finished();

private:
    QDBusPendingCall call(const QString& method, const QVariantList& arguments, int timeoutMs = -1);
    // Turns Punto on or off and reads the state after any answer.
    void change(bool on);
    // Sends SetConfig with only the option `Enabled`; the other settings keep their values.
    QDBusPendingCall write(bool on, int timeoutMs = -1);
    QDBusPendingCall setConfig(const QString& uri, const QVariantMap& config, int timeoutMs = -1);
    // Sends GetConfig and gives the answer to `use`, unless a newer read, a change or the end of Fcitx5 made
    // it outdated.
    void read(const QString& uri, std::function<void(const QDBusMessage&)> use);
    void onRead(State state);
    // Watches the settings directory or, until it exists, its nearest parent. True when the watched
    // directory changed.
    bool watchConfDir();

    QDBusConnection bus_;
    QString confDir_;
    QDBusServiceWatcher fcitxWatcher_;
    QFileSystemWatcher confWatcher_;
    // The start has not turned Punto on yet; tried at most once per appearance of Fcitx5.
    bool turnOnPending_ = false;
    bool turnOnTried_ = false;
    bool quitting_ = false;
    // Number of the latest refresh(); answers to older ones are dropped.
    int lastRead_ = 0;
};

}  // namespace punto::tray
