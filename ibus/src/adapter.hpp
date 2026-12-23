#pragma once

#include "hotkeys.hpp"
#include "output_queue.hpp"

#include <punto/controller.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace punto::ibus {

// Who got the focus. Both are empty when IBus does not tell: ibus-daemon learns that an engine wants to know
// them only after its first focus-in. IBus 1.5.34 then tells the same focus once more, with them.
struct FieldInfo {
    std::string client;   // e.g. "gnome-shell" for all Wayland applications, "gtk3-im:app" under XWayland
    std::string context;  // object path of the IBus input context
};

enum class Purpose { Other, Password, Terminal };

// Why a selection hotkey changes nothing.
enum class Refusal {
    Program,   // the field does not tell enough to replace its selection safely
    TooLong,   // the selected or the resulting text
    NoAnswer,  // the Shell extension did not tell the selection in time
};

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
    // Whether GNOME Shell delivers forwarded keys: it loses them unless the extension is attached.
    virtual bool keys_arrive() = 0;
    // The one numbers are read with.
    virtual std::string decimal_separator() = 0;
    // Asks the Shell extension for the primary selection; the answer comes with Adapter::primary_read(). False
    // when none is attached.
    virtual bool read_primary(std::uint32_t request) = 0;
    // 1 s, then Adapter::answer_expired().
    virtual void start_answer_limit() = 0;
    virtual void stop_answer_limit() = 0;
    // Tells the user why nothing happened.
    virtual void refuse(Refusal reason) = 0;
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
    void answer_expired();

    // Every change ends what is going on.
    void configure(Hotkeys hotkeys, Settings settings);

    // Client of the field focused last; empty when IBus did not tell it.
    [[nodiscard]] const std::string& client() const { return info_.client; }

    // Facts told by the Shell extension; kept in memory only.
    void set_program(const std::string& program);
    // The primary selection and the time of its last change; `too_long` when the text is left out for that.
    void primary_read(std::uint32_t request, std::chrono::steady_clock::time_point changed, bool too_long,
                      const std::string& text);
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
    [[nodiscard]] bool pressed(const RawKey& key);
    [[nodiscard]] bool released(const RawKey& key);
    // Whether the press only repeats that of the selection hotkey pressed last; notes a new one.
    [[nodiscard]] bool repeats(const RawKey& key);
    // Whether hotkeys work in the focused field.
    [[nodiscard]] bool works() const;
    // Whether an action in the field might lose or misplace text.
    [[nodiscard]] bool unsafe() const;
    // Whether the field told of a selection that is not outdated.
    [[nodiscard]] bool selection_reported() const;
    // The last report of the field without its selection, which does not count.
    [[nodiscard]] Report nothing_selected() const;
    // Goes on with what waits for the output, the own switch or the action: the action itself, then the keys held
    // back by it, then the switch. To be called at the end of every event: sends the collected text.
    void proceed();
    void go_on();
    // Sends the collected text; also needed before every effect that does not go through the queue.
    void flush();
    void refuse(Refusal reason);
    // Runs the action, or asks for the selection first.
    void start_action();
    // Lets the controller carry out the action on the selection of `field`.
    void run_action(const Report& field);
    void refuse_action(Refusal reason);
    // Ends the action without carrying it out.
    void cancel_action();
    // True when the key is held back by the action. A shortcut cancels it instead.
    [[nodiscard]] bool hold(const RawKey& key);
    void reset_field();
    // Passes what the controller committed during an event to the queue, as one text.
    void send_commits();
    // The client is an application by itself, neither GNOME Shell nor unknown.
    [[nodiscard]] bool is_application() const;
    [[nodiscard]] EraseWay way() const;
    // Whether characters of the field can be erased now. Else nothing may be replaced: the text would only be added.
    [[nodiscard]] bool can_erase() const;
    void start_field();
    void end_field();
    // Asks for the wanted engine as soon as all output is sent.
    void request_switch();
    // The events held back during the own switch count now.
    void end_switch();

    Host& host_;
    OutputQueue queue_;
    Controller controller_;
    Hotkeys hotkeys_;
    Settings settings_;

    // The focused field; all Wayland applications share one context, so every focus-in counts as a new one.
    std::optional<FieldId> field_;
    std::uint64_t fields_ = 0;
    FieldInfo info_;
    Purpose purpose_ = Purpose::Other;
    bool can_report_ = false;
    bool reports_text_ = false;  // it reported a text that is not empty
    std::optional<Report> report_;
    std::chrono::steady_clock::time_point reported_at_;
    // The last report of the previous field, or from before the replacement of a selection, until the field sent
    // a different one: IBus may repeat it.
    std::optional<Report> previous_report_;
    // Selections from before this time do not count.
    std::chrono::steady_clock::time_point outdated_at_;

    Layout engine_ = Layout::Us;  // of the active engine
    // The layout of the latest switch the controller asked for. It counts as the active one until the next
    // typed character, also when nobody carries the switch out: the hotkey pressed again then converts back.
    std::optional<Layout> requested_;
    std::optional<Layout> wanted_;     // the switch to ask the extension for
    std::optional<Layout> switching_;  // the engine asked for, until it has the focus
    enum class HeldBack { Reset, FocusOut };
    std::vector<HeldBack> held_back_;  // since then

    // The selection hotkey pressed last, until its release, another key or a new field.
    struct HeldHotkey {
        std::uint32_t code = 0;
        std::chrono::steady_clock::time_point pressed;  // the latest press, repeated ones included
    };
    std::optional<HeldHotkey> held_hotkey_;
    // A selection hotkey that has not taken effect.
    struct Action {
        KeyPress press;
        bool asked = false;  // for the primary selection; before that it waits for the output and the own switch
    };
    std::optional<Action> action_;
    std::uint32_t request_ = 0;            // number of the latest request for the primary selection
    std::deque<RawKey> held_keys_;         // pressed during the action, with their releases
    Modifiers now_held_;                // after the latest key event, also when keys are held back
    std::optional<Report> running_on_;  // what the controller is told of the field during run_action()
    std::string commits_;               // of the controller, not yet passed to the queue
    std::size_t erasing_ = 0;       // told by the controller, not yet passed to the queue
    bool text_follows_ = false;     // the timer of the text runs
    std::vector<std::uint32_t> consumed_;  // codes of the pressed hotkeys: their releases are consumed as well
    std::optional<std::chrono::steady_clock::time_point> backspace_passed_;

    std::string program_;
};

}  // namespace punto::ibus
