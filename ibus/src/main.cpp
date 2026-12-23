// The IBus engine program of Punto, started by ibus-daemon with the option --ibus.

#include "engine.hpp"
#include "link.hpp"

#include <ibus.h>

#include <cstdio>
#include <optional>
#include <string_view>

namespace {

// Name of the component in the component file.
constexpr const char* kBusName = "org.freedesktop.IBus.Punto";
constexpr const char* kSchema = "org.punto.ibus";
constexpr const char* kEnabledKey = "enabled";

// The settings, or null when their schema is not installed: g_settings_new() would end the program then.
GSettings* open_settings() {
    auto* source = g_settings_schema_source_get_default();
    auto* schema = source != nullptr ? g_settings_schema_source_lookup(source, kSchema, TRUE) : nullptr;
    if (schema == nullptr) {
        g_warning("Punto: the settings schema %s is not installed", kSchema);
        return nullptr;
    }
    auto* settings = g_settings_new_full(schema, nullptr, nullptr);
    g_settings_schema_unref(schema);
    return settings;
}

void apply_settings(GSettings* settings, const gchar*, gpointer host) {
    punto::ibus::guarded([&] {
        static_cast<punto::ibus::IBusHost*>(host)->adapter().set_enabled(
            g_settings_get_boolean(settings, kEnabledKey) != FALSE);
    });
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2 || std::string_view(argv[1]) != "--ibus") {
        std::fprintf(stderr, "Usage: %s --ibus\nStarted by ibus-daemon.\n", argv[0]);
        return 2;
    }
    ibus_init();
    IBusBus* bus = ibus_bus_new();
    g_object_ref_sink(bus);
    if (!ibus_bus_is_connected(bus)) {
        g_warning("Punto: no connection to ibus-daemon");
        return 1;
    }
    GMainLoop* loop = g_main_loop_new(nullptr, FALSE);
    g_signal_connect_swapped(bus, "disconnected", G_CALLBACK(g_main_loop_quit), loop);
    {
        std::optional<punto::ibus::Link> link;
        punto::ibus::IBusHost host([&link](punto::Layout layout) { return link && link->switch_engine(layout); });
        link.emplace(host.adapter());
        GSettings* settings = open_settings();
        if (settings != nullptr) {
            g_signal_connect(settings, "changed::enabled", G_CALLBACK(apply_settings), &host);
            apply_settings(settings, nullptr, &host);
        }
        host.serve(ibus_bus_get_connection(bus));
        ibus_bus_request_name(bus, kBusName, 0);
        g_main_loop_run(loop);
        g_clear_object(&settings);
        link.reset();  // before the host it uses
    }
    g_main_loop_unref(loop);
    g_object_unref(bus);
    return 0;
}
