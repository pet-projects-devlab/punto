#pragma once

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QObject>

namespace punto::tray {

// Waits until the desktop has a tray area. Qt asks for it once per process and remembers "no", so the
// icon must not be created earlier.
class TrayArea : public QObject {
    Q_OBJECT

public:
    explicit TrayArea(QDBusConnection bus);

    void start();

signals:
    // Sent once, when a tray host is registered.
    void ready();

private slots:
    void check();

private:
    QDBusConnection bus_;
    QDBusServiceWatcher watcher_;
    bool ready_ = false;
};

}  // namespace punto::tray
