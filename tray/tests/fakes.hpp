#pragma once

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QString>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariantMap>

#include <functional>
#include <utility>

namespace punto::tray::test {

// Runs the event loop until `done` holds; false after `timeoutMs`.
inline bool wait_for(const std::function<bool()>& done, int timeoutMs = 3000) {
    QElapsedTimer elapsed;
    elapsed.start();
    while (!done()) {
        if (elapsed.elapsed() > timeoutMs) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents | QEventLoop::AllEvents, 10);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QTimer::singleShot(5, [] {});  // wakes up the next pass
    }
    return true;
}

// Lets everything already on its way arrive.
inline void settle(int ms = 200) {
    wait_for([] { return false; }, ms);
}

// A connection of its own to the test bus, so the program under test talks to the fake over the bus.
class BusClient {
public:
    BusClient() : name_(QStringLiteral("punto-fake-%1").arg(++counter_)) {}
    ~BusClient() { QDBusConnection::disconnectFromBus(name_); }
    BusClient(const BusClient&) = delete;
    BusClient& operator=(const BusClient&) = delete;

    QDBusConnection& bus() { return bus_; }

private:
    static inline int counter_ = 0;
    QString name_;
    QDBusConnection bus_ = QDBusConnection::connectToBus(QDBusConnection::SessionBus, name_);
};

// The application menu of the test: only the entries added here exist while it lives.
class AppMenu {
public:
    AppMenu() : old_(qgetenv("XDG_DATA_DIRS")), hadOld_(qEnvironmentVariableIsSet("XDG_DATA_DIRS")) {
        QDir(dir_.path()).mkdir(QStringLiteral("applications"));
        qputenv("XDG_DATA_DIRS", dir_.path().toUtf8());
    }
    ~AppMenu() {
        if (hadOld_) {
            qputenv("XDG_DATA_DIRS", old_);
        } else {
            qunsetenv("XDG_DATA_DIRS");
        }
    }
    AppMenu(const AppMenu&) = delete;
    AppMenu& operator=(const AppMenu&) = delete;

    // Writes the entry `<path>.desktop` below the applications directory.
    bool add(const QString& path, const QByteArray& text) const {
        const auto file = dir_.path() + QStringLiteral("/applications/") + path + QStringLiteral(".desktop");
        QFile entry(file);
        return QDir().mkpath(QFileInfo(file).path()) && entry.open(QIODevice::WriteOnly) &&
               entry.write(text) == text.size();
    }

private:
    QTemporaryDir dir_;
    QByteArray old_;
    bool hadOld_;
};

// The option descriptions in the answer of GetConfig: `a(sa(sssva{sv}))`.
struct OptionInfo {
    QString name;
    QString type;
    QString description;
    QDBusVariant defaultValue;
    QVariantMap properties;
};
struct TypeInfo {
    QString name;
    QList<OptionInfo> options;
};

inline QDBusArgument& operator<<(QDBusArgument& out, const OptionInfo& option) {
    out.beginStructure();
    out << option.name << option.type << option.description << option.defaultValue << option.properties;
    out.endStructure();
    return out;
}
inline const QDBusArgument& operator>>(const QDBusArgument& in, OptionInfo& option) {
    in.beginStructure();
    in >> option.name >> option.type >> option.description >> option.defaultValue >> option.properties;
    in.endStructure();
    return in;
}
inline QDBusArgument& operator<<(QDBusArgument& out, const TypeInfo& type) {
    out.beginStructure();
    out << type.name << type.options;
    out.endStructure();
    return out;
}
inline const QDBusArgument& operator>>(const QDBusArgument& in, TypeInfo& type) {
    in.beginStructure();
    in >> type.name >> type.options;
    in.endStructure();
    return in;
}

// Fcitx5 with the Punto addon, as the tray sees it on the bus: the interface Controller1 answers with the
// types of the real one, a boolean option being the string "True" or "False".
class FakeFcitx : public QDBusVirtualObject {
    Q_OBJECT

public:
    struct Call {
        QString member;
        QString target;      // the URI or the addon name
        QVariantMap values;  // the configuration given to SetConfig
    };

    explicit FakeFcitx(const QString& enabled = QStringLiteral("True")) {
        qDBusRegisterMetaType<OptionInfo>();
        qDBusRegisterMetaType<QList<OptionInfo>>();
        qDBusRegisterMetaType<TypeInfo>();
        qDBusRegisterMetaType<QList<TypeInfo>>();
        config[QStringLiteral("Enabled")] = enabled;
        config[QStringLiteral("ConvertKeys")] = QVariantMap{{QStringLiteral("0"), QStringLiteral("Pause")}};
        client_.bus().registerVirtualObject(QStringLiteral("/controller"), this);
    }
    ~FakeFcitx() override {
        leave();
        client_.bus().unregisterObject(QStringLiteral("/controller"));
    }

    bool join() { return client_.bus().registerService(QStringLiteral("org.fcitx.Fcitx5")); }
    void leave() { client_.bus().unregisterService(QStringLiteral("org.fcitx.Fcitx5")); }

    QString enabled() const { return config.value(QStringLiteral("Enabled")).toString(); }
    void setEnabled(const QString& value) { config[QStringLiteral("Enabled")] = value; }

    // The last used program and whether it is excluded, on the path `program` of the addon.
    QString program;
    bool excluded = false;
    static QString addonUri() { return QStringLiteral("fcitx://config/addon/punto"); }
    static QString programUri() { return addonUri() + QStringLiteral("/program"); }

    // The calls of `member`, only those for `target` if given.
    QList<Call> callsOf(const QString& member, const QString& target = {}) const {
        QList<Call> found;
        for (const auto& call : calls) {
            if (call.member == member && (target.isEmpty() || call.target == target)) {
                found.append(call);
            }
        }
        return found;
    }

    QVariantMap config;
    QList<Call> calls;
    bool failGet = false;      // GetConfig answers with an error
    bool failProgram = false;  // the addon is an older one without the path `program`
    bool failSet = false;      // SetConfig answers with an error and changes nothing
    bool neverAnswer = false;  // calls are recorded and left without an answer
    // The next GetConfig, or the next one for the program, answers later, with the values of the time of the
    // call.
    int nextGetDelayMs = 0;
    int nextProgramDelayMs = 0;

    QString introspect(const QString&) const override { return {}; }

    bool handleMessage(const QDBusMessage& message, const QDBusConnection& connection) override {
        if (message.interface() != QStringLiteral("org.fcitx.Fcitx.Controller1")) {
            return false;
        }
        const auto arguments = message.arguments();
        Call call{message.member(), arguments.value(0).toString(), {}};
        if (call.member == QStringLiteral("SetConfig")) {
            call.values = qdbus_cast<QVariantMap>(
                arguments.value(1).value<QDBusVariant>().variant().value<QDBusArgument>());
        }
        calls.append(call);
        if (neverAnswer) {
            return true;
        }
        const bool forProgram = call.target == programUri() && !failProgram;
        const bool known = call.target == addonUri() || forProgram;
        if (call.member == QStringLiteral("GetConfig")) {
            const QVariantMap programConfig{
                {QStringLiteral("Name"), program},
                {QStringLiteral("Excluded"), excluded ? QStringLiteral("True") : QStringLiteral("False")}};
            const auto answer =
                failGet || !known
                    ? error(message)
                    : message.createReply({QVariant::fromValue(QDBusVariant(forProgram ? programConfig : config)),
                                           QVariant::fromValue(description())});
            const int delay = std::exchange(forProgram ? nextProgramDelayMs : nextGetDelayMs, 0);
            if (delay == 0) {
                connection.send(answer);
            } else {
                QTimer::singleShot(delay, this, [answer, connection] { connection.send(answer); });
            }
            return true;
        }
        if (call.member == QStringLiteral("SetConfig")) {
            if (failSet || !known) {
                connection.send(error(message));
                return true;
            }
            if (forProgram) {
                if (call.values.value(QStringLiteral("Name")).toString() == program) {
                    excluded = call.values.value(QStringLiteral("Excluded")).toString() == QStringLiteral("True");
                }
                connection.send(message.createReply());
                return true;
            }
            for (auto it = call.values.cbegin(); it != call.values.cend(); ++it) {
                config[it.key()] = it.value();
            }
            connection.send(message.createReply());
            return true;
        }
        if (call.member == QStringLiteral("ConfigureAddon")) {
            connection.send(message.createReply());
            return true;
        }
        return false;
    }

private:
    static QDBusMessage error(const QDBusMessage& message) {
        return message.createErrorReply(QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"),
                                        QStringLiteral("Configuration does not exist."));
    }
    static QList<TypeInfo> description() {
        return {{QStringLiteral("PuntoConfig"),
                 {{QStringLiteral("Enabled"), QStringLiteral("Boolean"), QStringLiteral("Enabled"),
                   QDBusVariant(QStringLiteral("True")), {}}}}};
    }

    BusClient client_;
};

// The tray area of the desktop: org.kde.StatusNotifierWatcher with its property and signal.
class FakeTrayWatcher : public QDBusVirtualObject {
    Q_OBJECT

public:
    explicit FakeTrayWatcher(bool hostRegistered) : hostRegistered_(hostRegistered) {
        client_.bus().registerVirtualObject(path(), this);
    }
    ~FakeTrayWatcher() override {
        client_.bus().unregisterService(service());
        client_.bus().unregisterObject(path());
    }

    bool join() { return client_.bus().registerService(service()); }

    // A tray host appears; also sent by the real watcher for every further host.
    void registerHost() {
        hostRegistered_ = true;
        client_.bus().send(
            QDBusMessage::createSignal(path(), service(), QStringLiteral("StatusNotifierHostRegistered")));
    }

    QString introspect(const QString&) const override { return {}; }

    bool handleMessage(const QDBusMessage& message, const QDBusConnection& connection) override {
        if (message.interface() != QStringLiteral("org.freedesktop.DBus.Properties") ||
            message.member() != QStringLiteral("Get") ||
            message.arguments() !=
                QVariantList{service(), QStringLiteral("IsStatusNotifierHostRegistered")}) {
            return false;
        }
        connection.send(message.createReply(QVariant::fromValue(QDBusVariant(hostRegistered_))));
        return true;
    }

private:
    static QString service() { return QStringLiteral("org.kde.StatusNotifierWatcher"); }
    static QString path() { return QStringLiteral("/StatusNotifierWatcher"); }

    BusClient client_;
    bool hostRegistered_;
};

}  // namespace punto::tray::test

Q_DECLARE_METATYPE(punto::tray::test::OptionInfo)
Q_DECLARE_METATYPE(punto::tray::test::TypeInfo)
