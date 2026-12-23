#include "adapter.hpp"

#include <algorithm>
#include <utility>

namespace punto::ibus {

namespace {

using namespace std::chrono_literals;

constexpr std::uint32_t kBackSpace = 0xFF08;
constexpr std::uint32_t kPause = 0xFF13;
constexpr std::uint32_t kControlL = 0xFFE3;
constexpr std::uint32_t kControlLCode = 29;
// GNOME Shell speaks for all Wayland applications; every other client is an application by itself.
constexpr const char* kShell = "gnome-shell";
// ibus-daemon gives the focus to a context of its own while no application has it.
constexpr const char* kNobody = "fake";
// GTK under XWayland resets the field about 2 ms after a BackSpace or an own output.
constexpr std::chrono::milliseconds kOwnResetTime = 50ms;

Modifiers modifiers(std::uint32_t state) {
    using namespace key_state;
    return Modifiers{(state & kControl) != 0, (state & kAlt) != 0, (state & kShift) != 0,
                     (state & (kMod4 | kSuper)) != 0};
}

}  // namespace

Adapter::Adapter(Host& host) : host_(host), queue_(host), controller_(*this) {}

bool Adapter::key(Layout engine, const RawKey& key) {
    engine_ = engine;
    const bool consumed = key.released() ? released(key) : pressed(key);
    request_switch();
    return consumed;
}

bool Adapter::pressed(const RawKey& key) {
    if (key.keyval == kPause) {
        hotkey_consumed_ = false;
    }
    if (!field_ || purpose_ == Purpose::Password) {
        return queue_.hold(key);
    }
    const auto held = modifiers(key.state);
    const KeyInput input{key.keyval, held.ctrl, held.alt, held.super, key.text};
    KeyPress press{input, std::nullopt, static_cast<int>(key.keycode), false, held};
    if (key.keyval == kPause && !held.shift && !held.ctrl && !held.alt && !held.super) {
        press.hotkey = Hotkey::ConvertWord;
    }
    if (controller_.press(*field_, press)) {
        hotkey_consumed_ = key.keyval == kPause;
        queue_.key_pressed();
        return true;
    }
    controller_.typed(*field_, input);
    if (!input.text.empty() && !held.ctrl && !held.alt && !held.super) {
        requested_.reset();
    }
    if (queue_.hold(key)) {
        return true;
    }
    if (key.keyval == kBackSpace) {
        backspace_passed_ = host_.now();
    }
    return false;
}

bool Adapter::released(const RawKey& key) {
    if (key.keyval == kPause && std::exchange(hotkey_consumed_, false)) {
        return true;
    }
    return queue_.hold(key);
}

void Adapter::focus_in(Layout engine, const FieldInfo& field) {
    if (switching_) {
        if (field.client == kNobody) {
            focus_out();
            return;
        }
        if (engine == *switching_ && (field.context == info_.context || field.context.empty() || info_.context.empty())) {
            held_back_.clear();  // caused by the switch: the field is still the same
            engine_ = engine;
            // An engine that is not told its client must not rely on the previous one: see is_application().
            info_.client = field.client;
            queue_.set_way(way());
            end_switch();
            return;
        }
        held_back_.push_back(HeldBack::FocusOut);  // also when nobody told it
        end_switch();
    }
    focus_out();
    if (field.client == kNobody) {
        return;
    }
    engine_ = engine;
    info_ = field;
    purpose_ = Purpose::Other;
    can_report_ = false;
    start_field();
}

void Adapter::start_field() {
    field_ = std::to_string(++fields_);
    reports_text_ = false;
    queue_.focus_in(way());
    controller_.focus_in(*field_);
}

void Adapter::focus_out() {
    if (switching_) {
        held_back_.push_back(HeldBack::FocusOut);
        return;
    }
    end_field();
}

void Adapter::end_field() {
    if (!field_) {
        return;
    }
    // The queue first: it drops the text the controller then still commits.
    queue_.focus_out();
    controller_.focus_out(*field_);
    field_.reset();
    report_.reset();
    requested_.reset();
    wanted_.reset();
}

void Adapter::reset() {
    const auto last = std::max(backspace_passed_, queue_.last_output());
    if (is_application() && last && host_.now() - *last <= kOwnResetTime) {
        return;
    }
    if (switching_) {
        held_back_.push_back(HeldBack::Reset);
        return;
    }
    controller_.reset();
}

void Adapter::purpose(Purpose purpose) {
    const bool became_password = purpose == Purpose::Password && purpose_ != Purpose::Password;
    purpose_ = purpose;
    if (became_password && field_) {
        // Nothing of the field before may end here.
        end_field();
        start_field();
    }
    queue_.set_way(way());
}

void Adapter::capabilities(bool reports_text) {
    can_report_ = reports_text;
    queue_.set_way(way());
}

void Adapter::reported(const Report& report) {
    if (!field_ || purpose_ == Purpose::Password) {
        return;
    }
    report_ = report;
    if (!report.text.empty()) {
        reports_text_ = true;
        queue_.set_way(way());
    }
    queue_.reported(report);
    controller_.reported(*field_);
    request_switch();
}

bool Adapter::is_application() const {
    return !info_.client.empty() && info_.client != kShell;
}

EraseWay Adapter::way() const {
    if (purpose_ == Purpose::Terminal) {
        return EraseWay::InCommit;
    }
    // Never Direct for GNOME Shell: more characters than its copy of the text holds abort it.
    return is_application() && can_report_ && reports_text_ ? EraseWay::Direct : EraseWay::BackSpaces;
}

void Adapter::timer_expired(Timer timer) {
    controller_.timer_expired(timer);
    request_switch();
}

void Adapter::wait_expired() {
    queue_.wait_expired();
    request_switch();
}

void Adapter::switch_expired() {
    if (switching_) {
        requested_.reset();
        end_switch();
    }
}

void Adapter::request_switch() {
    if (!wanted_ || switching_ || text_follows_ || !queue_.idle()) {
        return;
    }
    const auto layout = *std::exchange(wanted_, std::nullopt);
    if (layout != engine_ && host_.switch_engine(layout)) {
        switching_ = layout;
        queue_.pause(true);
        host_.start_switch_limit();
    }
}

void Adapter::end_switch() {
    switching_.reset();
    host_.stop_switch_limit();
    for (const auto event : std::exchange(held_back_, {})) {
        if (event == HeldBack::Reset) {
            controller_.reset();
        } else {
            focus_out();
        }
    }
    queue_.pause(false);
    request_switch();
}

void Adapter::set_enabled(bool enabled) {
    controller_.configure(Settings{.enabled = enabled, .excluded_programs = {}});
    request_switch();
}

void Adapter::set_program(const std::string& program) {
    program_ = program;
}

void Adapter::set_primary(const std::string& text) {
    primary_ = text;
}

void Adapter::extension_gone() {
    program_.clear();
    primary_.clear();
}

void Adapter::commit(const FieldId& field, const std::string& text) {
    if (exists(field)) {
        queue_.commit(text);
    }
}

void Adapter::erase(const FieldId& field, std::size_t count) {
    // The queue gets it with the delay of its text, which the controller tells next.
    erasing_ = exists(field) ? count : 0;
}

void Adapter::tap_control(const FieldId&) {
    host_.send_key(RawKey{kControlL, kControlLCode, 0, {}});
    host_.send_key(RawKey{kControlL, kControlLCode, key_state::kControl | key_state::kRelease, {}});
}

void Adapter::switch_layout(const FieldId&, Layout layout) {
    requested_ = layout;
    wanted_ = layout;
}

void Adapter::start_timer(Timer timer, std::chrono::microseconds delay) {
    if (timer == Timer::Commit) {
        if (const auto count = std::exchange(erasing_, 0); count > 0) {
            queue_.erase(count, std::chrono::duration_cast<std::chrono::milliseconds>(delay));
        }
        // The queue paces the output, so the text may follow at the next turn of the main loop.
        delay = 0us;
        text_follows_ = true;
    }
    host_.start_timer(timer, delay);
}

void Adapter::stop_timer(Timer timer) {
    if (timer == Timer::Commit) {
        text_follows_ = false;
    }
    host_.stop_timer(timer);
}

void Adapter::clear_primary() {
    primary_.clear();
}

bool Adapter::exists(const FieldId& field) {
    return field_ == field;
}

std::string Adapter::program(const FieldId& field) {
    return exists(field) ? program_ : std::string{};
}

bool Adapter::password(const FieldId& field) {
    return exists(field) && purpose_ == Purpose::Password;
}

std::optional<Report> Adapter::report(const FieldId& field) {
    return exists(field) ? report_ : std::nullopt;
}

std::string Adapter::primary(const FieldId& field) {
    return exists(field) ? primary_ : std::string{};
}

std::optional<Layout> Adapter::layout(const FieldId&) {
    return requested_.value_or(engine_);
}

std::string Adapter::decimal_separator() {
    return ".";
}

}  // namespace punto::ibus
