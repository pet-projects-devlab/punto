#pragma once

#include <punto/layout.hpp>
#include <punto/session.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace punto {

// What a hotkey does with the selected text.
enum class SelectionAction { Convert, InvertCase, Transliterate, NumberToWords };

// What the adapter knows about the focused field when a selection hotkey is pressed: the text the field
// reports with its cursor and anchor in code points (empty when nothing is reported) and the primary
// selection (empty when there is none).
struct FieldState {
    std::string program;  // name of the program the field belongs to
    bool password = false;
    std::string text;
    std::size_t cursor = 0;
    std::size_t anchor = 0;
    std::string primary;
};

// What an adapter does on a selection hotkey. `erase` is 0 for a replacement: inserting `insert` replaces
// the selection. An undo erases `erase` characters left of the cursor first. Then the system layout is
// switched to `switch_to`, if set.
struct SelectionCommand {
    std::size_t erase = 0;
    std::string insert;
    std::optional<Layout> switch_to;
};

// Whether a key press makes a known primary selection out of date: every key except modifier and lock
// keys and Ctrl+C.
[[nodiscard]] bool outdates_primary(const KeyInput& input);

// Decides which text of the focused field is selected and what a selection hotkey does with it. One
// instance per focused field; not thread-safe.
class Selection {
public:
    // Another field got the focus: forgets everything.
    void focus();

    // The field reported its text: whether the text is not empty and whether a part of it is selected.
    void report(bool has_text, bool has_selection);

    // A key press: ends the possibility to undo unless it is a modifier or lock key.
    void key(const KeyInput& input);

    // Text was committed, the field was reset or the layout was switched by someone else: ends the
    // possibility to undo.
    void end_undo();

    // Returns the command for `action`; `current` is the active layout, if it is one the core knows.
    // `decimal_separator` is the one numbers are read with. std::nullopt when there is nothing to do.
    [[nodiscard]] std::optional<SelectionCommand> request(SelectionAction action, const FieldState& field,
                                                          std::optional<Layout> current,
                                                          std::string_view decimal_separator = ".");

private:
    // The undo of the last replacement and the action that repeats it.
    struct Undo {
        SelectionAction action;
        SelectionCommand command;
    };

    // The selected text of `field`: empty when nothing is selected, std::nullopt when the field must be
    // left alone (a password field, LibreOffice, a selection that may be reported only in part).
    std::optional<std::string> selected_text(const FieldState& field) const;

    // The command that replaces the selected `original` by `result`, if that changes anything; remembers
    // its undo, which goes back to the layout `current` when the replacement switches the layout.
    std::optional<SelectionCommand> replace(SelectionAction action, const std::string& original,
                                            std::string result, std::optional<Layout> switch_to,
                                            std::optional<Layout> current);

    // What the field has reported since it got the focus.
    bool reported_ = false;
    bool reported_text_ = false;
    bool reported_selection_ = false;
    std::optional<Undo> undo_;
};

}  // namespace punto
