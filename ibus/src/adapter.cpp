#include "adapter.hpp"

#include <punto/programs.hpp>

#include <algorithm>
#include <utility>

namespace punto::ibus {

namespace {

using namespace std::chrono_literals;

constexpr std::uint32_t kBackSpace = 0xFF08;
constexpr std::uint32_t kControlL = 0xFFE3;
constexpr std::uint32_t kControlLCode = 29;
// GNOME Shell speaks for all Wayland applications; every other client is an application by itself.
constexpr const char* kShell = "gnome-shell";
// ibus-daemon gives the focus to a context of its own while no application has it.
constexpr const char* kNobody = "fake";
// GTK under XWayland resets the field about 2 ms after a BackSpace or an own output.
constexpr std::chrono::milliseconds kOwnResetTime = 50ms;
// A held key repeats its press more often than this.
constexpr std::chrono::milliseconds kRepeatTime = 1s;
// The longest text replaced: a message of Wayland holds 4096 bytes, and one commit has to do. Applications cut
// the text they report at about the same length.
constexpr std::size_t kMaxBytes = 3900;

Modifiers modifiers(std::uint32_t state) {
    using namespace key_state;
    return Modifiers{(state & kControl) != 0, (state & kAlt) != 0, (state & kShift) != 0,
                     (state & (kMod4 | kSuper)) != 0};
}

// The modifiers still held after the release of `key`.
Modifiers still_held(const RawKey& key) {
    auto held = modifiers(key.state);
    switch (key.keyval) {
        case 0xFFE1:  // Shift, left and right
        case 0xFFE2:
            held.shift = false;
            break;
        case 0xFFE3:  // Control
        case 0xFFE4:
            held.ctrl = false;
            break;
        case 0xFFE7:  // Meta, which is Alt with Shift, and Alt
        case 0xFFE8:
        case 0xFFE9:
        case 0xFFEA:
            held.alt = false;
            break;
        case 0xFFEB:  // Super
        case 0xFFEC:
            held.super = false;
            break;
        default:
            break;
    }
    return held;
}

bool is_selection_hotkey(const std::optional<Hotkey>& hotkey) {
    return hotkey && *hotkey != Hotkey::ConvertWord;
}

// LibreOffice of any package. Its first read of a selection freezes what it tells of it.
bool is_libre_office(std::string program) {
    std::ranges::transform(program, program.begin(),
                           [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return program.find("libreoffice") != std::string::npos || program.starts_with("soffice");
}

// Byte offset of the character at `position`.
std::size_t offset(const std::string& text, std::size_t position) {
    std::size_t at = 0;
    for (; at < text.size(); ++at) {
        if ((static_cast<unsigned char>(text[at]) & 0xC0U) != 0x80U && position-- == 0) {
            break;
        }
    }
    return at;
}

// Whether the selection is too long, or may be longer than the report tells.
bool too_long(const Report& report) {
    const auto begin = offset(report.text, std::min(report.cursor, report.anchor));
    const auto end = offset(report.text, std::max(report.cursor, report.anchor));
    return end - begin > kMaxBytes ||
           (begin != end && report.text.size() > kMaxBytes && (begin == 0 || end == report.text.size()));
}

}  // namespace

Adapter::Adapter(Host& host) : host_(host), queue_(host), controller_(*this) {}

bool Adapter::key(Layout engine, const RawKey& key) {
    engine_ = engine;
    const bool consumed = key.released() ? released(key) : repeats(key) || pressed(key);
    request_switch();
    return consumed;
}

bool Adapter::works() const {
    return field_ && purpose_ != Purpose::Password && settings_.enabled &&
           !is_listed(settings_.excluded_programs, program_);
}

bool Adapter::unsafe() const {
    return purpose_ == Purpose::Terminal || is_libre_office(program_) || !reports_text_;
}

bool Adapter::repeats(const RawKey& key) {
    const auto now = host_.now();
    const auto last = std::exchange(held_hotkey_, std::nullopt);
    if (!works()) {
        return false;
    }
    const bool repeated = last && last->code == key.keycode && now - last->pressed <= kRepeatTime;
    if (repeated || is_selection_hotkey(hotkeys_.match(key.keyval, modifiers(key.state)))) {
        held_hotkey_ = HeldHotkey{key.keycode, now};
    }
    return repeated;
}

bool Adapter::pressed(const RawKey& key) {
    std::erase(consumed_, key.keycode);
    if (!field_ || purpose_ == Purpose::Password) {
        return queue_.hold(key);
    }
    const auto held = modifiers(key.state);
    const KeyInput input{key.keyval, held.ctrl, held.alt, held.super, key.text};
    const auto hotkey = works() ? hotkeys_.match(key.keyval, held) : std::nullopt;
    const KeyPress press{input, hotkey, static_cast<int>(key.keycode), false, held};
    if (is_selection_hotkey(hotkey)) {
        consumed_.push_back(key.keycode);
        queue_.key_pressed();
        if (held.alt && !held.ctrl) {
            // An application would open its menu for the lone Alt.
            host_.send_key(RawKey{kControlL, kControlLCode, 0, {}});
            host_.send_key(RawKey{kControlL, kControlLCode, key_state::kControl | key_state::kRelease, {}});
        }
        if (unsafe()) {
            host_.refuse(Refusal::Program);
        } else if (too_long(*report_)) {
            host_.refuse(Refusal::TooLong);
        } else {
            run(press, *report_);
        }
        return true;
    }
    const bool consumed = controller_.press(*field_, press);
    send_commits();
    if (consumed) {
        consumed_.push_back(key.keycode);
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
    if (held_hotkey_ && held_hotkey_->code == key.keycode) {
        held_hotkey_.reset();
    }
    controller_.release(still_held(key));
    if (std::erase(consumed_, key.keycode) > 0) {
        return true;
    }
    return queue_.hold(key);
}

void Adapter::run(const KeyPress& press, const Report& field) {
    const auto requested = requested_;
    const auto wanted = wanted_;
    running_on_ = field;
    controller_.reported(*field_);  // so that it takes the report as a new one
    send_commits();
    static_cast<void>(controller_.press(*field_, press));  // consumed in any case
    running_on_.reset();
    if (commits_.size() > kMaxBytes) {
        commits_.clear();
        requested_ = requested;
        wanted_ = wanted;
        controller_.reset();
        host_.refuse(Refusal::TooLong);
    }
    send_commits();
}

void Adapter::send_commits() {
    if (!commits_.empty()) {
        queue_.commit(std::exchange(commits_, {}));
    }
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
    held_hotkey_.reset();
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
    send_commits();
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
    send_commits();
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

void Adapter::configure(Hotkeys hotkeys, Settings settings) {
    hotkeys_ = std::move(hotkeys);
    settings_ = settings;
    controller_.configure(std::move(settings));
    send_commits();
    request_switch();
}

void Adapter::set_program(const std::string& program) {
    program_ = program;
}

void Adapter::set_primary(const std::string& text) {
    primary_ = text;
}

void Adapter::answer_expired() {}

void Adapter::primary_read(std::uint32_t, std::chrono::steady_clock::time_point, bool, const std::string&) {}

void Adapter::extension_gone() {
    program_.clear();
    primary_.clear();
}

void Adapter::commit(const FieldId& field, const std::string& text) {
    if (exists(field)) {
        commits_ += text;
    }
}

void Adapter::erase(const FieldId& field, std::size_t count) {
    // The queue gets it with the delay of its text, which the controller tells next.
    erasing_ = exists(field) ? count : 0;
}

void Adapter::tap_control(const FieldId&) {
    // Done at the press of the hotkey already.
}

void Adapter::switch_layout(const FieldId&, Layout layout) {
    requested_ = layout;
    wanted_ = layout;
}

void Adapter::start_timer(Timer timer, std::chrono::microseconds delay) {
    if (timer == Timer::Commit) {
        // A text committed before belongs to an earlier erasing.
        send_commits();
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
    if (!exists(field)) {
        return std::nullopt;
    }
    return running_on_ ? running_on_ : report_;
}

std::string Adapter::primary(const FieldId& field) {
    return exists(field) ? primary_ : std::string{};
}

std::optional<Layout> Adapter::layout(const FieldId&) {
    return requested_.value_or(engine_);
}

std::string Adapter::decimal_separator() {
    return host_.decimal_separator();
}

}  // namespace punto::ibus
