#include "link.hpp"

#include "engine.hpp"

#include <string_view>

namespace punto::ibus {

namespace {

constexpr const char* kName = "org.punto.IBus";
constexpr const char* kPath = "/org/punto/IBus";
constexpr const char* kInterface = "org.punto.IBus1";
constexpr const char* kNotAttached = "org.punto.IBus1.Error.NotAttached";

constexpr const char* kDescription = R"(<node>
  <interface name="org.punto.IBus1">
    <method name="Attach"/>
    <method name="Detach"/>
    <method name="SetProgram"><arg name="program" type="s" direction="in"/></method>
    <method name="SetPrimarySelection"><arg name="text" type="s" direction="in"/></method>
    <signal name="SwitchEngine"><arg name="engine" type="s"/></signal>
  </interface>
</node>)";

}  // namespace

Link::Link(Adapter& adapter) : adapter_(adapter) {
    owner_ = g_bus_own_name(G_BUS_TYPE_SESSION, kName, G_BUS_NAME_OWNER_FLAGS_NONE, on_bus, nullptr,
                            on_name_lost, this, nullptr);
}

Link::~Link() {
    if (watcher_ != 0) {
        g_bus_unwatch_name(watcher_);
    }
    g_bus_unown_name(owner_);
    g_clear_object(&connection_);
}

bool Link::switch_engine(Layout layout) {
    if (caller_.empty()) {
        return false;
    }
    return g_dbus_connection_emit_signal(connection_, caller_.c_str(), kPath, kInterface, "SwitchEngine",
                                         g_variant_new("(s)", engine_name(layout)), nullptr) != FALSE;
}

void Link::on_bus(GDBusConnection* connection, const gchar*, gpointer data) {
    auto* self = static_cast<Link*>(data);
    self->connection_ = G_DBUS_CONNECTION(g_object_ref(connection));
    // The engine must outlive the session bus.
    g_dbus_connection_set_exit_on_close(connection, FALSE);
    GDBusNodeInfo* node = g_dbus_node_info_new_for_xml(kDescription, nullptr);
    static const GDBusInterfaceVTable functions{on_call, nullptr, nullptr, {}};
    g_dbus_connection_register_object(connection, kPath, node->interfaces[0], &functions, self, nullptr,
                                      nullptr);
    g_dbus_node_info_unref(node);
}

void Link::on_name_lost(GDBusConnection* connection, const gchar*, gpointer data) {
    auto* self = static_cast<Link*>(data);
    if (!std::exchange(self->failure_logged_, true)) {
        g_warning("Punto: %s; the layout is not switched",
                  connection == nullptr ? "no session bus" : "the name org.punto.IBus is taken");
    }
}

void Link::on_caller_gone(GDBusConnection*, const gchar*, gpointer data) {
    guarded([&] { static_cast<Link*>(data)->detach(); });
}

void Link::on_call(GDBusConnection*, const gchar* sender, const gchar*, const gchar*, const gchar* method,
                   GVariant* arguments, GDBusMethodInvocation* invocation, gpointer data) {
    auto* self = static_cast<Link*>(data);
    const std::string_view called = method;
    bool served = true;
    guarded([&] {
        if (called == "Attach") {
            self->attach(sender);
        } else if (self->caller_ != sender) {
            served = false;
        } else if (called == "Detach") {
            self->detach();
        } else {
            const gchar* text = nullptr;
            g_variant_get(arguments, "(&s)", &text);
            if (called == "SetProgram") {
                self->adapter_.set_program(text);
            } else {
                self->adapter_.set_primary(text);
            }
        }
    });
    if (served) {
        g_dbus_method_invocation_return_value(invocation, nullptr);
    } else {
        g_dbus_method_invocation_return_dbus_error(invocation, kNotAttached, "Another caller is attached");
    }
}

void Link::attach(const std::string& caller) {
    if (caller == caller_) {
        return;
    }
    detach();
    caller_ = caller;
    watcher_ = g_bus_watch_name_on_connection(connection_, caller_.c_str(), G_BUS_NAME_WATCHER_FLAGS_NONE,
                                              nullptr, on_caller_gone, this, nullptr);
}

void Link::detach() {
    if (watcher_ != 0) {
        g_bus_unwatch_name(std::exchange(watcher_, 0));
    }
    caller_.clear();
    adapter_.extension_gone();
}

}  // namespace punto::ibus
