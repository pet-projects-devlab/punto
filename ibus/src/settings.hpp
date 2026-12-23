#pragma once

#include "adapter.hpp"

#include <gio/gio.h>

#include <string>

namespace punto::ibus {

// Passes the settings of the schema `org.punto.ibus` to the adapter, now and after each change. Without the
// schema the defaults of the adapter stay.
class SettingsReader {
public:
    explicit SettingsReader(Adapter& adapter);
    ~SettingsReader();
    SettingsReader(const SettingsReader&) = delete;
    SettingsReader& operator=(const SettingsReader&) = delete;

private:
    void apply();

    Adapter& adapter_;
    GSettings* settings_;  // null without the schema
};

// The decimal separator of the region set in GNOME, else that of the environment, else a dot. Read at each
// call; the locale of the program stays as it is.
std::string decimal_separator();

}  // namespace punto::ibus
