#pragma once

#include "adapter.hpp"

#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace punto::ibus::test {

using Lines = std::vector<std::string>;

// Writes the output into one list, a line per effect, and has a clock set by hand.
class FakeHost : public Host {
public:
    Lines log;
    std::chrono::steady_clock::time_point time{std::chrono::hours(1)};
    std::optional<std::chrono::milliseconds> wait;
    std::map<Timer, std::chrono::microseconds> timers;
    bool switch_limit = false;
    bool answer_limit = false;
    bool attached = false;      // the extension switches, reads and tells the refusals
    bool arrive = true;         // forwarded keys do, which needs the extension as well
    std::uint32_t request = 0;  // the latest one for the primary selection
    std::string separator = ".";
    std::vector<std::uint32_t> states;  // of the key events

    void commit(const std::string& text) override { log.push_back("commit " + text); }
    void backspaces(std::size_t count) override { log.push_back("backspace " + std::to_string(count)); }
    void delete_before(std::size_t count) override { log.push_back("delete " + std::to_string(count)); }
    void send_key(const RawKey& key) override {
        states.push_back(key.state);
        log.push_back((key.released() ? "release " : "key ") + (key.text.empty() ? hex(key.keyval) : key.text));
    }
    void start_wait(std::chrono::milliseconds delay) override { wait = delay; }
    void stop_wait() override { wait.reset(); }
    std::chrono::steady_clock::time_point now() override { return time; }
    void start_timer(Timer timer, std::chrono::microseconds delay) override { timers[timer] = delay; }
    void stop_timer(Timer timer) override { timers.erase(timer); }
    void start_switch_limit() override { switch_limit = true; }
    void stop_switch_limit() override { switch_limit = false; }
    bool switch_engine(Layout layout) override {
        if (attached) {
            log.emplace_back(layout == Layout::Us ? "switch us" : "switch ru");
        }
        return attached;
    }
    bool keys_arrive() override { return arrive; }
    std::string decimal_separator() override { return separator; }
    bool read_primary(std::uint32_t number) override {
        if (attached) {
            request = number;
            log.push_back("read " + std::to_string(number));
        }
        return attached;
    }
    void start_answer_limit() override { answer_limit = true; }
    void stop_answer_limit() override { answer_limit = false; }
    void refuse(Refusal reason) override {
        log.emplace_back(reason == Refusal::Program   ? "refuse program"
                         : reason == Refusal::TooLong ? "refuse too-long"
                                                      : "refuse no-answer");
    }

    // The output since the last call.
    Lines take() { return std::exchange(log, {}); }

private:
    static std::string hex(std::uint32_t value) {
        std::string digits;
        for (; value != 0; value /= 16) {
            digits.insert(digits.begin(), "0123456789abcdef"[value % 16]);
        }
        return digits;
    }
};

// The keycode is any number that differs between keys.
inline RawKey press(std::uint32_t keyval, std::string text = {}, std::uint32_t state = 0) {
    return RawKey{keyval, keyval | 0x20U, state, std::move(text)};
}

inline RawKey release(std::uint32_t keyval, std::string text = {}, std::uint32_t state = 0) {
    return press(keyval, std::move(text), state | key_state::kRelease);
}

// A report of `text` with the cursor at its end.
inline Report at_end(const std::string& text) {
    std::size_t length = 0;
    for (const char c : text) {
        length += (static_cast<unsigned char>(c) & 0xC0U) != 0x80U ? 1 : 0;
    }
    return Report{text, length, length};
}

}  // namespace punto::ibus::test
