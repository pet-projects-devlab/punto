#pragma once

#include <punto/last_word.hpp>
#include <punto/layout.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace punto {

// A key press in a platform-neutral form. Shift is not represented: its effect is already in `keysym`
// and `text`. Key releases are never passed to the core.
struct KeyInput {
    std::uint32_t keysym = 0;  // X11 keysym of the processed key (layout applied)
    bool ctrl = false;
    bool alt = false;
    bool super = false;
    std::string text;  // UTF-8 text the key produces; empty for keys without text
};

// What an adapter does on a conversion request: erase `erase` characters left of the cursor, then
// insert `insert`, then switch the system layout to `switch_to`.
struct Command {
    std::size_t erase = 0;
    std::string insert;
    Layout switch_to = Layout::Us;
};

// Follows one input field through key presses, text committed by the input method and field resets,
// and turns a conversion request into a command. One instance per focused field; not thread-safe.
class Session {
public:
    // Applies the key rules: a modifier or lock key alone is ignored; a key with Ctrl, Alt or Super
    // starts over; BackSpace removes the last tracked character; a key with text types it; any other
    // key starts over.
    void key(const KeyInput& input);

    // Types UTF-8 text committed by the input method.
    void commit(std::string_view utf8);

    // Forgets the tracked text (focus change, application reset, manual layout switch).
    void reset();

    // Returns the command converting the last word from `current`; `switch_to` is always the other
    // layout; with nothing tracked nothing is erased or inserted.
    [[nodiscard]] Command convert(Layout current);

private:
    LastWord word_;
};

}  // namespace punto
