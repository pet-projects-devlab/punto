#pragma once

#include <punto/layout.hpp>
#include <punto/selection.hpp>
#include <punto/session.hpp>

#include <chrono>
#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace punto {

// Names an input field of the host. An id is never reused for another field, so a delayed text cannot
// reach a wrong one.
using FieldId = std::string;

enum class Hotkey { ConvertWord, ConvertSelection, InvertCase, Transliterate, NumberToWords };

// Commit: the text that follows an erasing. Undo: the start of an undo after the modifiers are released.
enum class Timer { Commit, Undo };

struct Modifiers {
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    bool super = false;
};

struct KeyPress {
    KeyInput input;                // the processed key, for the tracking rules
    std::optional<Hotkey> hotkey;  // matched by the adapter; ConvertWord wins when the key has several
    int code = 0;                  // physical key, 0 when unknown
    bool repeat = false;           // sent by a held key
    Modifiers held;                // held during the press
};

// A text reported by a field, positions in code points.
struct Report {
    std::string text;
    std::size_t cursor = 0;
    std::size_t anchor = 0;
    bool operator==(const Report&) const = default;
};

struct Settings {
    bool enabled = true;
    std::vector<std::string> excluded_programs;
};

// What a controller needs from the input method framework (the host). Facts are read synchronously: an
// adapter whose host tells them asynchronously keeps the latest ones.
class Port {
public:
    virtual ~Port() = default;

    // Effects. Before returning, commit() may call committed() of the controller and switch_layout() may
    // call reset(). A reset during commit() counts as one from outside and ends the undo: an adapter whose
    // host resets the field because of a commit must keep that reset back.

    virtual void commit(const FieldId& field, const std::string& text) = 0;
    // Erases `count` characters left of the cursor.
    virtual void erase(const FieldId& field, std::size_t count) = 0;
    // Presses and releases Control in the application.
    virtual void tap_control(const FieldId& field) = 0;
    // The controller ignores resets only during this call. An adapter whose host switches later must keep
    // back the focus and reset events its own switch causes, and may delay the switch until the waiting
    // text is committed.
    virtual void switch_layout(const FieldId& field, Layout layout) = 0;
    // Starts a one-shot timer, again if it is running; its end is told by timer_expired().
    virtual void start_timer(Timer timer, std::chrono::microseconds delay) = 0;
    virtual void stop_timer(Timer timer) = 0;
    // Clears the host's copy of the primary selection, so that only a newer one is used.
    virtual void clear_primary() = 0;

    // Facts.

    virtual bool exists(const FieldId& field) = 0;
    // Name of the program the field belongs to; empty when unknown.
    virtual std::string program(const FieldId& field) = 0;
    virtual bool password(const FieldId& field) = 0;
    // The text the host holds for the field; it may be outdated, e.g. left from the previous field.
    virtual std::optional<Report> report(const FieldId& field) = 0;
    virtual std::string primary(const FieldId& field) = 0;
    // The active layout, if it is one the core knows.
    virtual std::optional<Layout> layout(const FieldId& field) = 0;
    virtual std::string decimal_separator() = 0;
};

// The behavior every input-method adapter shares: takes the events of the input fields and decides what is
// erased, committed and switched, and when. The adapter matches the hotkeys, passes the events on and
// carries out the requests made through `Port`. One instance per adapter; not thread-safe.
class Controller {
public:
    // Starts enabled with no excluded program; calls nothing on the port, which must outlive it.
    explicit Controller(Port& port);

    // Every change ends what is going on, a started conversion by committing its text at once.
    void configure(Settings settings);

    // A key press before the input method gets it. Returns whether the adapter must consume it, so that
    // neither the input method nor the application gets the key.
    [[nodiscard]] bool press(const FieldId& field, const KeyPress& key);
    // A key release; `still_held` is without the released key itself.
    void release(const Modifiers& still_held);
    // A key press nobody consumed goes on to the application.
    void typed(const FieldId& field, const KeyInput& input);
    // The host committed a text, also one the controller asked for. A host that never tells about commits
    // does not call this.
    void committed(const FieldId& field, const std::string& text);

    void focus_in(const FieldId& field);
    void focus_out(const FieldId& field);
    // The focused field was reset or its layout switched.
    void reset();
    // The focused field reported its text; not to be called for another field.
    void reported(const FieldId& field);
    void timer_expired(Timer timer);

    // Name of the program that got the latest key press; empty when it has none.
    [[nodiscard]] const std::string& last_program() const;

private:
    [[nodiscard]] bool works_in(const FieldId& field);
    void convert_word(const FieldId& field);
    void run_selection_action(const FieldId& field, SelectionAction action, bool modifier_held);
    // What is known about the field now.
    FieldState field_state(const FieldId& field);
    // Tells `selection_` what the field reported, unless it may be the outdated text.
    void pass_report(const Report& report);
    // What both focus events have in common.
    void focus_changed(const FieldId& field);

    void run_waiting_undo();
    void cancel_undo();

    // Erases `erase` characters left of the cursor and commits `insert` after `delay`.
    void replace_typed(const FieldId& field, std::size_t erase, const std::string& insert,
                       std::chrono::microseconds delay);
    // Commits `text` in pieces the application accepts and remembers them as own commits.
    void commit_text(const FieldId& field, const std::string& text);
    // Commits the text waiting for its timer, if any.
    void flush_pending_commit();
    void switch_layout(const FieldId& field, Layout layout);

    Port& port_;
    Settings settings_;
    std::string last_program_;
    // One of each for the focused field: they start over on every focus change.
    Session session_;
    Selection selection_;
    // Code of the selection hotkey pressed last, while only its repeated presses follow; 0 otherwise.
    int held_code_ = 0;
    // An outdated text the host may still hold: of the field that lost the focus last, or from before the
    // last replacement; and whether a report arrived since then.
    std::optional<Report> outdated_report_;
    bool new_report_ = false;
    // Set during the own layout switch, so that it does not reset the session.
    bool switching_ = false;
    // Texts the controller committed that the host has not told about yet; it may do so after the key event.
    std::deque<std::string> own_commits_;
    // Text of the last tracked key: the host may then commit the same character itself (its layout differs
    // from the system one), which must not be tracked again.
    std::string last_key_text_;
    // The delayed commit; no text when none waits.
    FieldId pending_field_;
    std::string pending_text_;
    // The undo waiting for the release of the modifiers.
    struct WaitingUndo {
        FieldId field;
        SelectionAction action;
        SelectionCommand command;
    };
    std::optional<WaitingUndo> waiting_undo_;
    bool undo_timer_running_ = false;
};

}  // namespace punto
