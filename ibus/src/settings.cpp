#include "settings.hpp"

#include "engine.hpp"
#include "hotkeys.hpp"

#include <ibus.h>
#include <langinfo.h>
#include <locale.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace punto::ibus {

namespace {

constexpr const char* kSchema = "org.punto.ibus";
constexpr auto kWord = static_cast<std::size_t>(Hotkey::ConvertWord);
// In the order of `Hotkey`.
constexpr const char* kHotkeyKeys[] = {"convert-word", "convert-selection", "invert-case", "transliterate",
                                       "number-to-words"};

// The settings, or null when their schema is not installed: g_settings_new() would end the program then.
GSettings* open_settings(const char* id) {
    auto* source = g_settings_schema_source_get_default();
    auto* schema = source != nullptr ? g_settings_schema_source_lookup(source, id, TRUE) : nullptr;
    if (schema == nullptr) {
        return nullptr;
    }
    auto* settings = g_settings_new_full(schema, nullptr, nullptr);
    g_settings_schema_unref(schema);
    return settings;
}

// Reading a key the installed schema does not have would end the program, too.
bool has_key(GSettings* settings, const char* key) {
    GSettingsSchema* schema = nullptr;
    g_object_get(settings, "settings-schema", &schema, nullptr);
    const bool found = g_settings_schema_has_key(schema, key) != FALSE;
    g_settings_schema_unref(schema);
    return found;
}

std::optional<std::vector<std::string>> read_list(GSettings* settings, const char* key) {
    if (!has_key(settings, key)) {
        return std::nullopt;
    }
    gchar** values = g_settings_get_strv(settings, key);
    std::vector<std::string> list;
    for (gchar** value = values; *value != nullptr; ++value) {
        list.emplace_back(*value);
    }
    g_strfreev(values);
    return list;
}

std::uint32_t keyval_of(const std::string& name) {
    const guint keyval = ibus_keyval_from_name(name.c_str());
    return keyval == IBUS_KEY_VoidSymbol ? 0 : keyval;
}

// The word is erased while its hotkey may still be held, and a BackSpace with one of these modifiers does more
// than erase a character.
bool erases_safely(const Accelerator& hotkey) {
    return !hotkey.held.ctrl && !hotkey.held.alt && !hotkey.held.super;
}

Hotkeys read_hotkeys(GSettings* settings) {
    Hotkeys hotkeys;
    for (std::size_t action = 0; action < hotkeys.of.size(); ++action) {
        if (const auto entries = read_list(settings, kHotkeyKeys[action])) {
            hotkeys.of[action].clear();
            for (const auto& entry : *entries) {
                const auto accelerator = parse_accelerator(entry, keyval_of);
                if (accelerator && (action != kWord || erases_safely(*accelerator))) {
                    hotkeys.of[action].push_back(*accelerator);
                }
            }
        }
    }
    return hotkeys;
}

// The region set in GNOME; empty when none is.
std::string region() {
    std::string name;
    if (auto* settings = open_settings("org.gnome.system.locale")) {
        if (has_key(settings, "region")) {
            gchar* value = g_settings_get_string(settings, "region");
            name = value;
            g_free(value);
        }
        g_object_unref(settings);
    }
    return name;
}

// The decimal separator of the locale; "" is the one of the environment. Empty when the locale is not known.
std::string separator_of(const std::string& name) {
    const locale_t locale = newlocale(LC_NUMERIC_MASK, name.c_str(), static_cast<locale_t>(nullptr));
    if (locale == static_cast<locale_t>(nullptr)) {
        return {};
    }
    std::string separator = nl_langinfo_l(RADIXCHAR, locale);
    freelocale(locale);
    return separator;
}

}  // namespace

SettingsReader::SettingsReader(Adapter& adapter) : adapter_(adapter), settings_(open_settings(kSchema)) {
    if (settings_ == nullptr) {
        g_warning("Punto: the settings schema %s is not installed", kSchema);
        return;
    }
    g_signal_connect_swapped(settings_, "changed",
                             G_CALLBACK(+[](SettingsReader* self) { guarded([self] { self->apply(); }); }), this);
    guarded([this] { apply(); });
}

SettingsReader::~SettingsReader() {
    if (settings_ != nullptr) {
        g_signal_handlers_disconnect_by_data(settings_, this);
        g_object_unref(settings_);
    }
}

void SettingsReader::apply() {
    adapter_.configure(read_hotkeys(settings_),
                       Settings{.enabled = !has_key(settings_, "enabled") ||
                                           g_settings_get_boolean(settings_, "enabled") != FALSE,
                                .excluded_programs = read_list(settings_, "excluded-programs").value_or(
                                    std::vector<std::string>{})});
}

std::string decimal_separator() {
    // An empty name would already mean the environment.
    for (const auto& name : {region(), std::string{}}) {
        if (auto separator = separator_of(name); !separator.empty()) {
            return separator;
        }
    }
    return ".";
}

}  // namespace punto::ibus
