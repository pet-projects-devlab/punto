#pragma once

#include <punto/controller.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace punto::ibus {

// How the characters left of the cursor are erased.
enum class EraseWay {
    InCommit,    // DEL characters in front of the text, in the same commit (terminals)
    Direct,      // the application is asked to delete them; never for the client gnome-shell
    BackSpaces,  // forwarded keys; the text then waits until the application has handled them
};

// The longest text sent at once: a message of Wayland holds 4096 bytes, and one commit has to do. Applications cut
// the text they report at about the same length.
inline constexpr std::size_t kMaxBytes = 3900;

// Bits of the IBus key state.
namespace key_state {
inline constexpr std::uint32_t kShift = 1U << 0;
inline constexpr std::uint32_t kControl = 1U << 2;
inline constexpr std::uint32_t kAlt = 1U << 3;  // Mod1
inline constexpr std::uint32_t kMod4 = 1U << 6;
inline constexpr std::uint32_t kSuper = 1U << 26;
inline constexpr std::uint32_t kHyper = 1U << 27;
inline constexpr std::uint32_t kMeta = 1U << 28;
inline constexpr std::uint32_t kRelease = 1U << 30;
}  // namespace key_state

// A key event as IBus tells it.
struct RawKey {
    std::uint32_t keyval = 0;
    std::uint32_t keycode = 0;  // evdev code
    std::uint32_t state = 0;    // with the release bit
    std::string text;           // UTF-8 text of the key; empty for keys without text

    [[nodiscard]] bool released() const { return (state & key_state::kRelease) != 0; }
};

// A key that is, or is pressed with, Ctrl, Alt, Super, Meta or Hyper: a shortcut, perhaps of the desktop.
[[nodiscard]] bool is_shortcut(const RawKey& key);

// Carries out the output at once.
class OutputSink {
public:
    virtual ~OutputSink() = default;
    virtual void commit(const std::string& text) = 0;
    // Presses and releases BackSpace `count` times, never more than a portion of the queue.
    virtual void backspaces(std::size_t count) = 0;
    // Asks the application to delete the characters. Never called for the client gnome-shell: more characters
    // than its copy of the text holds abort GNOME Shell and end the session.
    virtual void delete_before(std::size_t count) = 0;
    virtual void send_key(const RawKey& key) = 0;
    // One-shot, restarts; its end is told by OutputQueue::wait_expired().
    virtual void start_wait(std::chrono::milliseconds delay) = 0;
    virtual void stop_wait() = 0;
    virtual std::chrono::steady_clock::time_point now() = 0;
};

// Sends erasing, text and following keys to the focused field strictly in order. Forwarded keys and committed
// text reach a Wayland application by two channels and overtake each other, so what follows BackSpaces waits
// until the field reports the erased text, or for a limited time. GNOME Shell keeps only the last of several
// commits in a row, so text is collected, with the characters of the held keys, until flush() or another output.
// Pure logic, not thread-safe.
class OutputQueue {
public:
    explicit OutputQueue(OutputSink& sink);

    void focus_in(EraseWay way);
    // The way of the replacements not started yet.
    void set_way(EraseWay way);
    // To be called before the controller hears of the focus loss: a text it then still commits is dropped,
    // because its erasing never started. The text of a started replacement is kept for the return of the field,
    // or the erased one when the erasing was not sent completely.
    void focus_out();
    // Sent together with the next text, which waits for `delay` where the field reports no text.
    void erase(std::size_t count, std::chrono::milliseconds delay);
    void commit(const std::string& text);
    // A key was pressed in the field that is not passed to hold().
    void key_pressed();
    // To be called for every key event that goes on to the application. True: the key is held back and sent
    // later, the caller consumes it.
    [[nodiscard]] bool hold(const RawKey& key);
    void reported(const Report& report);
    void wait_expired();
    // Sends a key that is held back outside of the queue, as the held ones of the queue.
    void send_held(const RawKey& key);
    // Sends the collected text; to be called at the end of every event. `more_held`: keys are held back outside of
    // the queue, too.
    void flush(bool more_held = false);
    // While on, no replacement starts.
    void pause(bool on);
    // Nothing waits.
    [[nodiscard]] bool idle() const;
    // Time of the latest output, if any.
    [[nodiscard]] std::optional<std::chrono::steady_clock::time_point> last_output() const;

private:
    struct Erasing {
        std::size_t count = 0;
        std::chrono::milliseconds delay{};
    };
    struct Replacement {
        Erasing erasing;
        std::string text;
    };
    using Entry = std::variant<Replacement, std::string, RawKey>;

    // The text of a started replacement whose field lost the focus.
    struct Kept {
        std::string text;
        Report expected;  // what the field reports when it comes back
        std::chrono::steady_clock::time_point since;
    };

    // Sends the next BackSpaces of the first entry.
    void send_portion();
    void collect(const std::string& text);
    void send_collected();
    // Keeps the text of the first entry, a started replacement.
    void keep_text();
    // Sends the entries in their order, up to a replacement that has to wait.
    void send();

    OutputSink& sink_;
    bool focused_ = false;
    bool paused_ = false;
    EraseWay way_ = EraseWay::BackSpaces;
    // An erasing whose text is not known yet.
    std::optional<Erasing> erasing_;
    std::deque<Entry> entries_;
    // BackSpaces of the first entry are sent, its text is not.
    bool waiting_ = false;
    std::size_t erased_ = 0;  // how many of them
    std::chrono::steady_clock::time_point erased_at_;
    std::optional<std::chrono::steady_clock::time_point> last_output_;
    // The field sent a report that is not empty since it got the focus.
    bool reports_text_ = false;
    // The last report before the queue had something to send, and all since then.
    std::vector<Report> reports_;
    std::optional<Kept> kept_;
    // A key was pressed in the field since it got the focus.
    bool key_pressed_ = false;
    std::string collected_;  // text not sent yet
    // A held key was sent as a key event: the characters after it are, too, until nothing is held any more.
    bool sends_keys_ = false;
    // Codes of held presses that were not sent as key events: their releases are not either.
    std::vector<std::uint32_t> swallowed_;
};

}  // namespace punto::ibus
