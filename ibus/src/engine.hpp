#pragma once

#include "adapter.hpp"

#include <ibus.h>

#include <chrono>
#include <cstdint>
#include <exception>
#include <functional>
#include <string>
#include <utility>

namespace punto::ibus {

// Runs a handler called by GLib; an exception must not escape into C code. The texts of the exceptions are
// those of the standard library and never contain typed text.
template <typename F>
void guarded(F&& handler) noexcept {
    try {
        handler();
    } catch (const std::exception& e) {
        g_warning("Punto: %s", e.what());
    } catch (...) {
        g_warning("Punto: unknown exception");
    }
}

// A one-shot timer of the main loop.
class Timeout {
public:
    explicit Timeout(std::function<void()> expired) : expired_(std::move(expired)) {}
    ~Timeout() { stop(); }
    Timeout(const Timeout&) = delete;
    Timeout& operator=(const Timeout&) = delete;

    void start(std::chrono::microseconds delay);
    void stop();

private:
    std::function<void()> expired_;
    guint source_ = 0;
};

// Name of the engine with the layout, as in the component file.
const char* engine_name(Layout layout);

// The host of the adapter on IBus: creates the engines for ibus-daemon, passes their events to the adapter and
// sends its output through the engine with the focus.
class IBusHost final : public Host {
public:
    // What the Shell extension is asked for; false when none is attached.
    struct Extension {
        std::function<bool(Layout)> switch_engine;
        std::function<bool(std::uint32_t)> read_primary;
        std::function<void(Refusal)> refuse;
        std::function<bool()> attached;
    };

    explicit IBusHost(Extension extension);
    ~IBusHost() override;
    IBusHost(const IBusHost&) = delete;
    IBusHost& operator=(const IBusHost&) = delete;

    // Offers the engines on the connection to ibus-daemon.
    void serve(GDBusConnection* connection);
    Adapter& adapter() { return adapter_; }

    // The engine that got the focus last, also while it has none any more; output goes there.
    [[nodiscard]] IBusEngine* focused() const { return focused_; }
    void focus(IBusEngine* engine, Layout layout, const FieldInfo& field);
    // The engine object is about to go.
    void destroyed(IBusEngine* engine);

    void commit(const std::string& text) override;
    void backspaces(std::size_t count) override;
    void delete_before(std::size_t count) override;
    void send_key(const RawKey& key) override;
    void start_wait(std::chrono::milliseconds delay) override { wait_.start(delay); }
    void stop_wait() override { wait_.stop(); }
    std::chrono::steady_clock::time_point now() override { return std::chrono::steady_clock::now(); }
    void start_timer(Timer timer, std::chrono::microseconds delay) override { timeout(timer).start(delay); }
    void stop_timer(Timer timer) override { timeout(timer).stop(); }
    void start_switch_limit() override;
    void stop_switch_limit() override { switch_limit_.stop(); }
    bool switch_engine(Layout layout) override { return extension_.switch_engine(layout); }
    bool keys_arrive() override { return extension_.attached(); }
    std::string decimal_separator() override;
    bool read_primary(std::uint32_t request) override { return extension_.read_primary(request); }
    void start_answer_limit() override;
    void stop_answer_limit() override { answer_limit_.stop(); }
    void refuse(Refusal reason) override { extension_.refuse(reason); }

private:
    Timeout& timeout(Timer timer) { return timer == Timer::Commit ? commit_ : undo_; }

    Extension extension_;
    Adapter adapter_{*this};
    Timeout wait_{[this] { adapter_.wait_expired(); }};
    Timeout commit_{[this] { adapter_.timer_expired(Timer::Commit); }};
    Timeout undo_{[this] { adapter_.timer_expired(Timer::Undo); }};
    Timeout switch_limit_{[this] { adapter_.switch_expired(); }};
    Timeout answer_limit_{[this] { adapter_.answer_expired(); }};
    IBusFactory* factory_ = nullptr;
    IBusEngine* focused_ = nullptr;
};

}  // namespace punto::ibus
