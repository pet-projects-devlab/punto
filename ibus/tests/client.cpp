#include "client.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

namespace punto::ibus::test {

namespace {

// Physical keys (evdev codes) the engine distinguishes; any other number will do for letters.
std::uint32_t code_of(std::uint32_t keyval) {
    switch (keyval) {
        case IBUS_KEY_BackSpace:
            return 14;
        case IBUS_KEY_Pause:
            return 119;
        case IBUS_KEY_Shift_L:
            return 42;
        default:
            return 16 + keyval % 32;
    }
}

}  // namespace

IBusBus* bus() {
    static IBusBus* const connection = [] {
        ibus_init();
        return ibus_bus_new();
    }();
    REQUIRE(ibus_bus_is_connected(connection));
    return connection;
}

bool activate(const std::string& engine) {
    const bool active = ibus_bus_set_global_engine(bus(), engine.c_str()) && active_engine() == engine;
    // The application learns from a signal that the engine wants its text.
    run_for(std::chrono::milliseconds(30));
    return active;
}

std::string active_engine() {
    IBusEngineDesc* engine = ibus_bus_get_global_engine(bus());
    if (engine == nullptr) {
        return {};
    }
    g_object_ref_sink(engine);
    std::string name = ibus_engine_desc_get_name(engine);
    g_object_unref(engine);
    return name;
}

bool run_until(const std::function<bool()>& done, std::chrono::milliseconds limit) {
    bool expired = false;
    const guint source = g_timeout_add(
        static_cast<guint>(limit.count()),
        [](gpointer data) -> gboolean {
            *static_cast<bool*>(data) = true;
            return G_SOURCE_CONTINUE;
        },
        &expired);
    while (!done() && !expired) {
        g_main_context_iteration(nullptr, TRUE);
    }
    g_source_remove(source);
    return done();
}

void run_for(std::chrono::milliseconds time) {
    run_until([] { return false; }, time);
}

Client::Client(const std::string& name, std::chrono::milliseconds delay, Reports reports)
    : context_(ibus_bus_create_input_context(bus(), name.c_str())), delay_(delay), reports_(reports) {
    REQUIRE(context_ != nullptr);
    ibus_input_context_set_capabilities(
        context_, reports == Reports::All ? IBUS_CAP_FOCUS | IBUS_CAP_SURROUNDING_TEXT : IBUS_CAP_FOCUS);
    g_signal_connect(context_, "commit-text", G_CALLBACK(on_commit), this);
    g_signal_connect(context_, "forward-key-event", G_CALLBACK(on_forward), this);
    g_signal_connect(context_, "delete-surrounding-text", G_CALLBACK(on_delete), this);
}

Client::~Client() {
    for (const auto source : sources_) {
        g_source_remove(source);
    }
    g_signal_handlers_disconnect_by_data(context_, this);
    ibus_input_context_focus_out(context_);
    ibus_proxy_destroy(IBUS_PROXY(context_));
    g_object_unref(context_);
}

void Client::focus_in(const std::string& field_text) {
    text = field_text;
    commits_.clear();
    ibus_input_context_focus_in(context_);
    report();
}

void Client::focus_out() {
    ibus_input_context_focus_out(context_);
}

void Client::purpose(IBusInputPurpose purpose) {
    ibus_input_context_set_content_type(context_, purpose, IBUS_INPUT_HINT_NONE);
}

bool Client::key(std::uint32_t keyval, std::uint32_t state) {
    const bool passed = !ibus_input_context_process_key_event(context_, keyval, code_of(keyval), state);
    if (passed && (state & IBUS_RELEASE_MASK) == 0) {
        handle(keyval);
    }
    return passed;
}

bool Client::tap(std::uint32_t keyval, std::uint32_t state) {
    const bool pressed = key(keyval, state);
    const bool released = key(keyval, state | IBUS_RELEASE_MASK);
    return pressed && released;
}

bool Client::type(const std::string& ascii) {
    return std::ranges::all_of(ascii, [this](char c) { return tap(static_cast<unsigned char>(c)); });
}

bool Client::hotkey() {
    const bool pressed = key(IBUS_KEY_Pause, 0);
    const bool released = key(IBUS_KEY_Pause, IBUS_RELEASE_MASK);
    return !pressed && !released;
}

void Client::on_commit(IBusInputContext*, IBusText* text, Client* self) {
    const std::string committed = ibus_text_get_text(text);
    self->commits_.push_back(committed);
    for (const char c : committed) {
        if (c == '\x7f') {
            self->backspace();
        } else {
            self->text += c;
        }
    }
    self->report();
}

void Client::on_forward(IBusInputContext*, guint keyval, guint, guint state, Client* self) {
    if ((state & IBUS_RELEASE_MASK) != 0) {
        return;
    }
    if (self->delay_.count() == 0) {
        self->handle(keyval);
        return;
    }
    self->delayed_.push_back(keyval);
    self->sources_.push_back(g_timeout_add(static_cast<guint>(self->delay_.count()), on_delayed, self));
}

gboolean Client::on_delayed(gpointer data) {
    auto* self = static_cast<Client*>(data);
    self->sources_.erase(self->sources_.begin());
    const auto keyval = self->delayed_.front();
    self->delayed_.erase(self->delayed_.begin());
    self->handle(keyval);
    return G_SOURCE_REMOVE;
}

void Client::on_delete(IBusInputContext*, gint offset, guint count, Client* self) {
    ++self->deletions_;
    CHECK(offset == -static_cast<gint>(count));
    for (guint i = 0; i < count; ++i) {
        self->backspace();
    }
    self->report();
}

void Client::handle(std::uint32_t keyval) {
    if (keyval == IBUS_KEY_BackSpace) {
        backspace();
    } else if (keyval >= 0x20 && keyval < 0x7F) {
        text += static_cast<char>(keyval);
    }
    report();
}

void Client::backspace() {
    while (!text.empty()) {
        const auto last = static_cast<unsigned char>(text.back());
        text.pop_back();
        if ((last & 0xC0U) != 0x80U) {
            break;
        }
    }
}

void Client::report() {
    if (reports_ == Reports::None) {
        return;
    }
    IBusText* reported = ibus_text_new_from_string(text.c_str());
    const auto end = static_cast<guint32>(g_utf8_strlen(text.c_str(), -1));
    ibus_input_context_set_surrounding_text(context_, reported, end, end);
}

}  // namespace punto::ibus::test
