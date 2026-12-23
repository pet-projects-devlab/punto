#pragma once

#include "output_queue.hpp"

#include <punto/controller.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace punto::ibus {

// Who got the focus.
struct FieldInfo {
    std::string client;   // e.g. "gnome-shell" for all Wayland applications, "gtk3-im:app" under XWayland
    std::string context;  // object path of the IBus input context
};

enum class Purpose { Other, Password, Terminal };

// What the adapter needs from the program around it.
class Host : public OutputSink {
public:
    // One-shot, restarts; its end is told by Adapter::timer_expired().
    virtual void start_timer(Timer timer, std::chrono::microseconds delay) = 0;
    virtual void stop_timer(Timer timer) = 0;
    // 500 ms, then Adapter::switch_expired().
    virtual void start_switch_limit() = 0;
    virtual void stop_switch_limit() = 0;
    // Asks the Shell extension to make the engine of `layout` active; false when none is attached.
    virtual bool switch_engine(Layout layout) = 0;
};

// Connects the controller with the events of the two IBus engines: decides what a field is, keeps the facts
// the controller asks for, and sends its output through the queue. No IBus types; not thread-safe.
class Adapter : public Port {
public:
    explicit Adapter(Host& host);

    // Events of the engine with the focus.

    // Returns whether the key is consumed.
    [[nodiscard]] bool key(Layout engine, const RawKey& key);
    void focus_in(Layout engine, const FieldInfo& field);
    void focus_out();
    void reset();
    void purpose(Purpose purpose);
    // Whether the application is able to report its text.
    void capabilities(bool reports_text);
    void reported(const Report& report);

    void timer_expired(Timer timer);
    void wait_expired();
    void switch_expired();

    void set_enabled(bool enabled);

    // Facts told by the Shell extension; kept in memory only.
    void set_program(const std::string& program);
    void set_primary(const std::string& text);
    void extension_gone();

    // Port, for the controller.
    void commit(const FieldId& field, const std::string& text) override;
    void erase(const FieldId& field, std::size_t count) override;
    void tap_control(const FieldId& field) override;
    void switch_layout(const FieldId& field, Layout layout) override;
    void start_timer(Timer timer, std::chrono::microseconds delay) override;
    void stop_timer(Timer timer) override;
    void clear_primary() override;
    bool exists(const FieldId& field) override;
    std::string program(const FieldId& field) override;
    bool password(const FieldId& field) override;
    std::optional<Report> report(const FieldId& field) override;
    std::string primary(const FieldId& field) override;
    std::optional<Layout> layout(const FieldId& field) override;
    std::string decimal_separator() override;

private:
    Host& host_;
    OutputQueue queue_;
    Controller controller_;
};

}  // namespace punto::ibus
