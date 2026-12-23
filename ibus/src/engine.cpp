#include "engine.hpp"

#include "settings.hpp"

#include <optional>
#include <utility>

namespace {

using punto::Layout;
using punto::ibus::guarded;
using punto::ibus::IBusHost;
using punto::ibus::Purpose;
using punto::ibus::RawKey;

// The GObject behind an active engine. Every switch of the input source destroys it and creates another one,
// so all state lives in the adapter; only what IBus told about the context is kept here.
struct PuntoEngine {
    IBusEngine parent;
    IBusHost* host;
    Layout layout;
    // Whether IBus told the content type and the capabilities: a new object does not know those of its field.
    gboolean type_known, capabilities_known;
    guint content_purpose;
};
struct PuntoEngineClass {
    IBusEngineClass parent;
};

G_DEFINE_TYPE(PuntoEngine, punto_engine, IBUS_TYPE_ENGINE)

PuntoEngine* punto(IBusEngine* engine) {
    return reinterpret_cast<PuntoEngine*>(engine);
}

IBusEngineClass* parent_class() {
    return IBUS_ENGINE_CLASS(punto_engine_parent_class);
}

bool has_focus(IBusEngine* engine) {
    return punto(engine)->host != nullptr && punto(engine)->host->focused() == engine;
}

// The text a key types; control characters are none.
std::string key_text(guint keyval) {
    const gunichar character = ibus_keyval_to_unicode(keyval);
    if (character < 0x20 || character == 0x7F) {
        return {};
    }
    char utf8[6];
    return std::string(utf8, static_cast<std::size_t>(g_unichar_to_utf8(character, utf8)));
}

void tell_purpose(IBusEngine* engine) {
    auto purpose = Purpose::Other;
    switch (punto(engine)->content_purpose) {
        case IBUS_INPUT_PURPOSE_PASSWORD:
        case IBUS_INPUT_PURPOSE_PIN:
            purpose = Purpose::Password;
            break;
        case IBUS_INPUT_PURPOSE_TERMINAL:
            purpose = Purpose::Terminal;
            break;
        default:
            break;
    }
    punto(engine)->host->adapter().purpose(purpose);
}

void tell_capabilities(IBusEngine* engine) {
    punto(engine)->host->adapter().capabilities((engine->client_capabilities & IBUS_CAP_SURROUNDING_TEXT) != 0);
}

gboolean process_key_event(IBusEngine* engine, guint keyval, guint keycode, guint state) {
    bool consumed = false;
    guarded([&] {
        if (has_focus(engine)) {
            consumed = punto(engine)->host->adapter().key(punto(engine)->layout,
                                                          RawKey{keyval, keycode, state, key_text(keyval)});
        }
    });
    return consumed ? TRUE : FALSE;
}

// Tells the application with the focus that its text is wanted.
void ask_for_text(IBusEngine* engine) {
    ibus_engine_get_surrounding_text(engine, nullptr, nullptr, nullptr);
}

void focus_in_id(IBusEngine* engine, const gchar* object_path, const gchar* client) {
    guarded([&] {
        if (punto(engine)->host == nullptr) {
            return;
        }
        punto(engine)->host->focus(
            engine, punto(engine)->layout,
            {client != nullptr ? client : "", object_path != nullptr ? object_path : ""});
        if (punto(engine)->type_known) {
            tell_purpose(engine);
        }
        if (punto(engine)->capabilities_known) {
            tell_capabilities(engine);
        }
        // When the engine was enabled, at the start of a session, perhaps no application had the focus.
        ask_for_text(engine);
    });
}

// Without the ids, as long as ibus-daemon does not know yet that the engine wants them.
void focus_in(IBusEngine* engine) {
    focus_in_id(engine, nullptr, nullptr);
}

void focus_out_id(IBusEngine* engine, const gchar*) {
    guarded([&] {
        if (has_focus(engine)) {
            punto(engine)->host->adapter().focus_out();
        }
    });
}

void focus_out(IBusEngine* engine) {
    focus_out_id(engine, nullptr);
}

void reset(IBusEngine* engine) {
    guarded([&] {
        if (has_focus(engine)) {
            punto(engine)->host->adapter().reset();
        }
    });
    parent_class()->reset(engine);
}

void enable(IBusEngine* engine) {
    parent_class()->enable(engine);
    ask_for_text(engine);
}

void set_surrounding_text(IBusEngine* engine, IBusText* text, guint cursor, guint anchor) {
    guarded([&] {
        const char* utf8 = ibus_text_get_text(text);
        if (has_focus(engine) && utf8 != nullptr) {
            punto(engine)->host->adapter().reported({utf8, cursor, anchor});
        }
    });
    parent_class()->set_surrounding_text(engine, text, cursor, anchor);
}

void set_capabilities(IBusEngine* engine, guint capabilities) {
    parent_class()->set_capabilities(engine, capabilities);
    guarded([&] {
        engine->client_capabilities = capabilities;
        punto(engine)->capabilities_known = TRUE;
        if (has_focus(engine)) {
            tell_capabilities(engine);
        }
    });
}

void set_content_type(IBusEngine* engine, guint purpose, guint hints) {
    parent_class()->set_content_type(engine, purpose, hints);
    guarded([&] {
        punto(engine)->type_known = TRUE;
        punto(engine)->content_purpose = purpose;
        if (has_focus(engine)) {
            tell_purpose(engine);
        }
    });
}

void destroy(IBusObject* object) {
    auto* engine = reinterpret_cast<PuntoEngine*>(object);
    if (auto* host = std::exchange(engine->host, nullptr)) {
        guarded([&] { host->destroyed(&engine->parent); });
    }
    IBUS_OBJECT_CLASS(punto_engine_parent_class)->destroy(object);
}

void punto_engine_init(PuntoEngine*) {}

void punto_engine_class_init(PuntoEngineClass* klass) {
    auto* engine = IBUS_ENGINE_CLASS(klass);
    engine->process_key_event = process_key_event;
    engine->focus_in = focus_in;
    engine->focus_out = focus_out;
    engine->focus_in_id = focus_in_id;
    engine->focus_out_id = focus_out_id;
    engine->reset = reset;
    engine->enable = enable;
    engine->set_surrounding_text = set_surrounding_text;
    engine->set_capabilities = set_capabilities;
    engine->set_content_type = set_content_type;
    IBUS_OBJECT_CLASS(klass)->destroy = destroy;
}

std::optional<Layout> layout_of(const std::string& name) {
    for (const auto layout : {Layout::Us, Layout::Ru}) {
        if (name == punto::ibus::engine_name(layout)) {
            return layout;
        }
    }
    return std::nullopt;
}

IBusEngine* create_engine(IBusFactory* factory, const gchar* name, gpointer data) {
    static guint created = 0;
    const auto layout = layout_of(name);
    if (!layout) {
        return nullptr;
    }
    const std::string path = "/org/freedesktop/IBus/Engine/Punto/" + std::to_string(++created);
    // With the focus id the engine learns the client and the context of every field.
    auto* engine = static_cast<PuntoEngine*>(
        g_object_new(punto_engine_get_type(), "engine-name", name, "object-path", path.c_str(), "connection",
                     ibus_service_get_connection(IBUS_SERVICE(factory)), "has-focus-id", TRUE, nullptr));
    engine->host = static_cast<IBusHost*>(data);
    engine->layout = *layout;
    return &engine->parent;
}

}  // namespace

namespace punto::ibus {

namespace {

constexpr guint kBackSpaceCode = 14;  // evdev KEY_BACKSPACE; GNOME Shell adds the 8 of X11
constexpr std::chrono::milliseconds kSwitchLimit{500};
constexpr std::chrono::milliseconds kAnswerLimit{1000};

}  // namespace

void Timeout::start(std::chrono::microseconds delay) {
    stop();
    source_ = g_timeout_add(
        static_cast<guint>(std::chrono::ceil<std::chrono::milliseconds>(delay).count()),
        [](gpointer data) -> gboolean {
            auto* self = static_cast<Timeout*>(data);
            self->source_ = 0;
            guarded(self->expired_);
            return G_SOURCE_REMOVE;
        },
        this);
}

void Timeout::stop() {
    if (source_ != 0) {
        g_source_remove(std::exchange(source_, 0));
    }
}

const char* engine_name(Layout layout) {
    return layout == Layout::Us ? "punto-us" : "punto-ru";
}

IBusHost::IBusHost(Extension extension) : extension_(std::move(extension)) {}

IBusHost::~IBusHost() {
    g_clear_object(&factory_);
}

void IBusHost::serve(GDBusConnection* connection) {
    factory_ = ibus_factory_new(connection);
    g_object_ref_sink(factory_);
    g_signal_connect(factory_, "create-engine", G_CALLBACK(create_engine), this);
}

void IBusHost::focus(IBusEngine* engine, Layout layout, const FieldInfo& field) {
    focused_ = engine;
    adapter_.focus_in(layout, field);
}

void IBusHost::destroyed(IBusEngine* engine) {
    if (engine == focused_) {
        adapter_.focus_out();
        focused_ = nullptr;
    }
}

void IBusHost::commit(const std::string& text) {
    if (focused_ != nullptr) {
        ibus_engine_commit_text(focused_, ibus_text_new_from_string(text.c_str()));
    }
}

void IBusHost::backspaces(std::size_t count) {
    for (std::size_t i = 0; focused_ != nullptr && i < count; ++i) {
        ibus_engine_forward_key_event(focused_, IBUS_KEY_BackSpace, kBackSpaceCode, 0);
        ibus_engine_forward_key_event(focused_, IBUS_KEY_BackSpace, kBackSpaceCode, IBUS_RELEASE_MASK);
    }
}

void IBusHost::delete_before(std::size_t count) {
    // Checked here once more: this request can abort GNOME Shell and end the session.
    if (focused_ != nullptr && !adapter_.client().empty() && adapter_.client() != "gnome-shell") {
        ibus_engine_delete_surrounding_text(focused_, -static_cast<gint>(count), static_cast<guint>(count));
    }
}

void IBusHost::send_key(const RawKey& key) {
    if (focused_ != nullptr) {
        ibus_engine_forward_key_event(focused_, key.keyval, key.keycode, key.state);
    }
}

std::string IBusHost::decimal_separator() {
    return ibus::decimal_separator();
}

void IBusHost::start_switch_limit() {
    switch_limit_.start(kSwitchLimit);
}

void IBusHost::start_answer_limit() {
    answer_limit_.start(kAnswerLimit);
}

}  // namespace punto::ibus
