#pragma once

#include "adapter.hpp"

#include <gio/gio.h>

#include <string>
#include <utility>

namespace punto::ibus {

// The D-Bus interface `org.punto.IBus1` for the Shell extension: takes the focused program and the primary
// selection from the caller attached last and asks it for another engine. Without a session bus, the name or
// an extension the engine works on, but switches nothing.
class Link {
public:
    explicit Link(Adapter& adapter);
    ~Link();
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;

    // Asks the attached caller to activate the engine of `layout`; false when none is attached.
    bool switch_engine(Layout layout);

private:
    static void on_bus(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_name_lost(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_caller_gone(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_call(GDBusConnection* connection, const gchar* sender, const gchar* path,
                        const gchar* interface, const gchar* method, GVariant* arguments,
                        GDBusMethodInvocation* invocation, gpointer data);

    void attach(const std::string& caller);
    void detach();

    Adapter& adapter_;
    guint owner_ = 0;
    guint watcher_ = 0;
    GDBusConnection* connection_ = nullptr;
    std::string caller_;  // unique name on the bus; empty when none is attached
    bool failure_logged_ = false;
};

}  // namespace punto::ibus
