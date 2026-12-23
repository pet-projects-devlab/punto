#pragma once

#include "adapter.hpp"

#include <gio/gio.h>

#include <cstdint>
#include <string>
#include <utility>

namespace punto::ibus {

// The D-Bus interface `org.punto.IBus1` for the Shell extension: takes the focused program from
// the caller attached last and asks it for another engine, the primary selection and a message to the user.
// Without a session bus, the name or an extension the engine works on, but switches nothing and replaces nothing
// that needs BackSpaces in GNOME Shell.
class Link {
public:
    explicit Link(Adapter& adapter);
    ~Link();
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;

    [[nodiscard]] bool attached() const { return !caller_.empty(); }
    // Asks the attached caller to activate the engine of `layout`; false when none is attached.
    bool switch_engine(Layout layout);
    // Asks it for the primary selection, which goes to the adapter; false when none is attached.
    bool read_primary(std::uint32_t request);
    // Lets it tell the user why nothing happened.
    void refuse(Refusal reason);

private:
    static void on_bus(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_name_lost(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_caller_gone(GDBusConnection* connection, const gchar* name, gpointer data);
    static void on_call(GDBusConnection* connection, const gchar* sender, const gchar* path,
                        const gchar* interface, const gchar* method, GVariant* arguments,
                        GDBusMethodInvocation* invocation, gpointer data);

    // Sends a signal to the attached caller only; false when there is none. Takes `arguments`.
    bool emit(const char* signal, GVariant* arguments);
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
