#include "addon_link.hpp"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QFileInfo>
#include <QVariantMap>

#include <utility>

namespace punto::tray {

namespace {

const auto kService = QStringLiteral("org.fcitx.Fcitx5");
const auto kPath = QStringLiteral("/controller");
const auto kInterface = QStringLiteral("org.fcitx.Fcitx.Controller1");
const auto kConfigUri = QStringLiteral("fcitx://config/addon/punto");
const auto kEnabled = QStringLiteral("Enabled");
// Fcitx5 sends option values as strings and ignores a real D-Bus boolean.
const auto kTrue = QStringLiteral("True");
const auto kFalse = QStringLiteral("False");
constexpr int kQuitTimeoutMs = 2000;

// The state in an answer to GetConfig; an error or an addon without `Enabled` is Unavailable.
AddonLink::State state_of(const QDBusMessage& answer) {
    using State = AddonLink::State;
    if (answer.type() != QDBusMessage::ReplyMessage) {
        return State::Unavailable;
    }
    const auto config = answer.arguments().value(0).value<QDBusVariant>().variant();
    if (config.metaType() != QMetaType::fromType<QDBusArgument>()) {
        return State::Unavailable;
    }
    const auto argument = config.value<QDBusArgument>();
    if (argument.currentType() != QDBusArgument::MapType) {
        return State::Unavailable;
    }
    const auto enabled = qdbus_cast<QVariantMap>(argument).value(kEnabled).toString();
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
                } else {
                    refresh();
                }
            });
    connect(&confWatcher_, &QFileSystemWatcher::directoryChanged, this, &AddonLink::refresh);
}

void AddonLink::start() {
    turnOnPending_ = true;
    watchConfDir();
    refresh();
}

void AddonLink::refresh() {
    const int read = ++lastRead_;
    auto* answer = new QDBusPendingCallWatcher(call(QStringLiteral("GetConfig"), {kConfigUri}), this);
    connect(answer, &QDBusPendingCallWatcher::finished, this, [this, read](QDBusPendingCallWatcher* finished) {
        finished->deleteLater();
        if (read == lastRead_) {
            onRead(state_of(finished->reply()));
        }
    });
}

void AddonLink::setEnabled(bool on) {
    auto* answer = new QDBusPendingCallWatcher(write(on), this);
    connect(answer, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* finished) {
        finished->deleteLater();
        refresh();  // also after an error: the state shown is always the one Fcitx5 reports
    });
}

void AddonLink::openSettings() { call(QStringLiteral("ConfigureAddon"), {QStringLiteral("punto")}); }

void AddonLink::turnOffAndFinish() {
    turnOnPending_ = false;
    auto* answer = new QDBusPendingCallWatcher(write(false, kQuitTimeoutMs), this);
    connect(answer, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* finishedCall) {
        finishedCall->deleteLater();
        emit finished();
    });
}

QDBusPendingCall AddonLink::write(bool on, int timeoutMs) {
    const QVariantMap config{{kEnabled, on ? kTrue : kFalse}};
    return call(QStringLiteral("SetConfig"), {kConfigUri, QVariant::fromValue(QDBusVariant(config))}, timeoutMs);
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
    watchConfDir();
    if (std::exchange(turnOnPending_, false) && state == State::Off) {
        setEnabled(true);
    }
}

void AddonLink::watchConfDir() {
    if (confWatcher_.directories().isEmpty() && QFileInfo(confDir_).isDir()) {
        confWatcher_.addPath(confDir_);
    }
}

}  // namespace punto::tray
