// The IBus engine program of Punto, started by ibus-daemon with the option --ibus.

#include "engine.hpp"
#include "link.hpp"
#include "settings.hpp"

#include <ibus.h>

#include <cstdint>
#include <cstdio>
#include <optional>
#include <string_view>

namespace {

// Name of the component in the component file.
constexpr const char* kBusName = "org.freedesktop.IBus.Punto";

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
        punto::ibus::IBusHost host({
            .switch_engine = [&link](punto::Layout layout) { return link && link->switch_engine(layout); },
            .read_primary = [&link](std::uint32_t request) { return link && link->read_primary(request); },
            .refuse =
                [&link](punto::ibus::Refusal reason) {
                    if (link) {
                        link->refuse(reason);
                    }
                },
            .attached = [&link] { return link && link->attached(); },
        });
        link.emplace(host.adapter());
        const punto::ibus::SettingsReader settings(host.adapter());
        host.serve(ibus_bus_get_connection(bus));
        ibus_bus_request_name(bus, kBusName, 0);
        g_main_loop_run(loop);
        link.reset();  // before the host it uses
    }
    g_main_loop_unref(loop);
    g_object_unref(bus);
    return 0;
}
