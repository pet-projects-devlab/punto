#include "addon_link.hpp"

#include <QDBusArgument>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QFileInfo>

#include <utility>

namespace punto::tray {

namespace {

const auto kService = QStringLiteral("org.fcitx.Fcitx5");
const auto kPath = QStringLiteral("/controller");
const auto kInterface = QStringLiteral("org.fcitx.Fcitx.Controller1");
const auto kConfigUri = QStringLiteral("fcitx://config/addon/punto");
// The last used program.
const auto kProgramUri = QStringLiteral("fcitx://config/addon/punto/program");
const auto kName = QStringLiteral("Name");
const auto kExcluded = QStringLiteral("Excluded");
const auto kEnabled = QStringLiteral("Enabled");
// Fcitx5 sends option values as strings and ignores a real D-Bus boolean.
const auto kTrue = QStringLiteral("True");
const auto kFalse = QStringLiteral("False");
constexpr int kQuitTimeoutMs = 2000;

// The options in an answer to GetConfig; none for an error.
QVariantMap options_of(const QDBusMessage& answer) {
    if (answer.type() != QDBusMessage::ReplyMessage) {
        return {};
    }
    const auto config = answer.arguments().value(0).value<QDBusVariant>().variant();
    if (config.metaType() != QMetaType::fromType<QDBusArgument>()) {
        return {};
    }
    const auto argument = config.value<QDBusArgument>();
    if (argument.currentType() != QDBusArgument::MapType) {
        return {};
    }
    return qdbus_cast<QVariantMap>(argument);
}

// The state in an answer to GetConfig; an error or an addon without `Enabled` is Unavailable.
AddonLink::State state_of(const QDBusMessage& answer) {
    using State = AddonLink::State;
    const auto enabled = options_of(answer).value(kEnabled).toString();
    if (enabled == kTrue) {
        return State::On;
    }
    return enabled == kFalse ? State::Off : State::Unavailable;
}

}  // namespace

AddonLink::AddonLink(QDBusConnection bus, QString confDir)
    : bus_(std::move(bus)),
      confDir_(std::move(confDir)),
      fcitxWatcher_(kService, bus_, QDBusServiceWatcher::WatchForOwnerChange) {
    connect(&fcitxWatcher_, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString&, const QString&, const QString& newOwner) {
                if (newOwner.isEmpty()) {
                    ++lastRead_;  // an answer of the Fcitx5 that has gone may still arrive
                    onRead(State::Unavailable);
                    emit programRead({}, false);
                } else {
                    turnOnTried_ = false;
                    refresh();
                }
            });
    connect(&confWatcher_, &QFileSystemWatcher::directoryChanged, this, [this](const QString& changed) {
        // Changes in a parent directory matter only when they bring the settings directory closer.
        if (watchConfDir() || changed == confDir_) {
            refresh();
        }
    });
}

void AddonLink::start() {
    turnOnPending_ = true;
    watchConfDir();
    refresh();
}

void AddonLink::refresh() {
    ++lastRead_;
    read(kConfigUri, [this](const QDBusMessage& answer) { onRead(state_of(answer)); });
    read(kProgramUri, [this](const QDBusMessage& answer) {
        const auto options = options_of(answer);
        emit programRead(options.value(kName).toString(), options.value(kExcluded).toString() == kTrue);
    });
}

void AddonLink::read(const QString& uri, std::function<void(const QDBusMessage&)> use) {
    auto* answer = new QDBusPendingCallWatcher(call(QStringLiteral("GetConfig"), {uri}), this);
    connect(answer, &QDBusPendingCallWatcher::finished, this,
            [this, number = lastRead_, use = std::move(use)](QDBusPendingCallWatcher* finished) {
                finished->deleteLater();
                if (number == lastRead_) {
                    use(finished->reply());
                }
            });
}

void AddonLink::setEnabled(bool on) {
    if (quitting_) {
        return;
    }
    turnOnPending_ = false;  // the user has chosen
    change(on);
}

void AddonLink::setExcluded(const QString& program, bool excluded) {
    if (quitting_) {
        return;
    }
    ++lastRead_;  // as in change()
    const auto request = setConfig(kProgramUri, {{kName, program}, {kExcluded, excluded ? kTrue : kFalse}});
    auto* answer = new QDBusPendingCallWatcher(request, this);
    connect(answer, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* finished) {
        finished->deleteLater();
        refresh();
    });
}

void AddonLink::change(bool on) {
    ++lastRead_;  // a read sent before the change would show the old state
    auto* answer = new QDBusPendingCallWatcher(write(on), this);
    connect(answer, &QDBusPendingCallWatcher::finished, this, [this, on](QDBusPendingCallWatcher* finished) {
        finished->deleteLater();
        if (on && !finished->isError()) {
            turnOnPending_ = false;
        }
        refresh();  // also after an error: the state shown is always the one Fcitx5 reports
    });
}

void AddonLink::openSettings() { call(QStringLiteral("ConfigureAddon"), {QStringLiteral("punto")}); }

void AddonLink::turnOffAndFinish() {
    quitting_ = true;
    turnOnPending_ = false;
    auto* answer = new QDBusPendingCallWatcher(write(false, kQuitTimeoutMs), this);
    connect(answer, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* finishedCall) {
        finishedCall->deleteLater();
        emit finished();
    });
}

QDBusPendingCall AddonLink::write(bool on, int timeoutMs) {
    return setConfig(kConfigUri, {{kEnabled, on ? kTrue : kFalse}}, timeoutMs);
}

QDBusPendingCall AddonLink::setConfig(const QString& uri, const QVariantMap& config, int timeoutMs) {
    return call(QStringLiteral("SetConfig"), {uri, QVariant::fromValue(QDBusVariant(config))}, timeoutMs);
}

QDBusPendingCall AddonLink::call(const QString& method, const QVariantList& arguments, int timeoutMs) {
    auto message = QDBusMessage::createMethodCall(kService, kPath, kInterface, method);
    message.setAutoStartService(false);
    message.setArguments(arguments);
    return bus_.asyncCall(message, timeoutMs);
}

void AddonLink::onRead(State state) {
    emit stateRead(state);
    if (state == State::Unavailable) {
        return;
    }
    if (state == State::On) {
        turnOnPending_ = false;
    } else if (turnOnPending_ && !std::exchange(turnOnTried_, true)) {
        change(true);
    }
}

bool AddonLink::watchConfDir() {
    const auto nearestExisting = [this] {
        QFileInfo dir(confDir_);
        while (!dir.isDir() && !dir.isRoot()) {
            dir.setFile(dir.path());
        }
        return dir.filePath();
    };
    bool changed = false;
    // Again after every step: the next directory may have been created before the watch was set.
    for (auto dir = nearestExisting(); !confWatcher_.directories().contains(dir); dir = nearestExisting()) {
        if (const auto old = confWatcher_.directories(); !old.isEmpty()) {
            confWatcher_.removePaths(old);
        }
        if (!confWatcher_.addPath(dir)) {
            break;
        }
        changed = true;
    }
    return changed;
}

}  // namespace punto::tray
