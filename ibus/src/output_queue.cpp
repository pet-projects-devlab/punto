#include "output_queue.hpp"

#include <algorithm>
#include <utility>

namespace punto::ibus {

namespace {

using namespace std::chrono_literals;

// How long the queue waits for a field that reports its text to confirm the erasing. LibreOffice Writer never
// does; a shorter limit breaks words in applications that are busy for longer.
constexpr std::chrono::milliseconds kConfirmLimit = 250ms;
// BackSpaces sent at once. Mutter closes the connection of a Wayland application, which ends it, when too many
// keys wait there: about 400 are enough for a text editor that is not busy with anything else.
constexpr std::size_t kPortion = 50;
// How long a text is kept for the return of its field.
constexpr std::chrono::seconds kKeepTime = 60s;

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

// `report` without the `count` characters left of the cursor; nothing when it cannot be the text from before
// the erasing.
std::optional<Report> without_erased(const Report& report, std::size_t count) {
    if (report.cursor != report.anchor || report.cursor < count) {
        return std::nullopt;
    }
    Report rest = report;
    rest.cursor = rest.anchor = report.cursor - count;
    const auto begin = offset(rest.text, rest.cursor);
    rest.text.erase(begin, offset(report.text, report.cursor) - begin);
    return rest;
}

}  // namespace

bool is_shortcut(const RawKey& key) {
    constexpr std::uint32_t kControlL = 0xFFE3;
    constexpr std::uint32_t kControlR = 0xFFE4;
    constexpr std::uint32_t kMetaL = 0xFFE7;  // Meta, Alt, Super and Hyper, left and right
    constexpr std::uint32_t kHyperR = 0xFFEE;
    using namespace key_state;
    return key.keyval == kControlL || key.keyval == kControlR ||
           (key.keyval >= kMetaL && key.keyval <= kHyperR) ||
           (key.state & (kControl | kAlt | kMod4 | kSuper | kHyper | kMeta)) != 0;
}

OutputQueue::OutputQueue(OutputSink& sink) : sink_(sink) {}

void OutputQueue::focus_in(EraseWay way) {
    focus_out();
    focused_ = true;
    way_ = way;
    reports_text_ = false;
    reports_.clear();
    key_pressed_ = false;
    if (kept_ && sink_.now() - kept_->since > kKeepTime) {
        kept_.reset();
    }
}

void OutputQueue::set_way(EraseWay way) {
    way_ = way;
}

void OutputQueue::focus_out() {
    focused_ = false;
    erasing_.reset();
    if (std::exchange(waiting_, false)) {
        sink_.stop_wait();
        keep_text();
    }
    entries_.clear();
}

void OutputQueue::keep_text() {
    const auto& started = std::get<Replacement>(entries_.front());
    // Typing raises the cursor and erasing lowers it: the report with the largest cursor is the whole text.
    const Report* whole = nullptr;
    for (const auto& report : reports_) {
        if (without_erased(report, erased_) && (whole == nullptr || report.cursor >= whole->cursor)) {
            whole = &report;
        }
    }
    if (whole == nullptr) {
        return;
    }
    Kept kept{started.text, *without_erased(*whole, erased_), sink_.now()};
    if (erased_ < started.erasing.count) {
        // The rest stays in the field, so what is erased already comes back instead.
        const auto begin = offset(whole->text, whole->cursor - erased_);
        kept.text = whole->text.substr(begin, offset(whole->text, whole->cursor) - begin);
    }
    if (kept.expected.text.empty()) {
        return;  // any empty field would match
    }
    bool other_replacement = false;
    for (auto entry = entries_.begin() + 1; entry != entries_.end(); ++entry) {
        if (const auto* key = std::get_if<RawKey>(&*entry)) {
            const bool printable = !key->text.empty() && static_cast<unsigned char>(key->text[0]) >= 0x20 &&
                                   key->text[0] != 0x7F;
            if (!key->released() && printable) {
                kept.text += key->text;
            }
        } else if (std::holds_alternative<Replacement>(*entry)) {
            other_replacement = true;
        } else if (!other_replacement) {
            kept.text += std::get<std::string>(*entry);  // the next piece of a long text
        }
    }
    kept_ = std::move(kept);
}

void OutputQueue::erase(std::size_t count, std::chrono::milliseconds delay) {
    if (focused_) {
        if (idle() && reports_.size() > 1) {
            reports_.erase(reports_.begin(), reports_.end() - 1);
        }
        erasing_ = Erasing{count, delay};
    }
}

void OutputQueue::commit(const std::string& text) {
    if (!focused_) {
        return;
    }
    if (const auto erasing = std::exchange(erasing_, std::nullopt)) {
        entries_.emplace_back(Replacement{*erasing, text});
    } else {
        entries_.emplace_back(text);
    }
    send();
}

void OutputQueue::key_pressed() {
    key_pressed_ = true;
}

bool OutputQueue::hold(const RawKey& key) {
    key_pressed_ = key_pressed_ || !key.released();
    if (entries_.empty()) {
        return false;
    }
    // A release goes the way of its press: overtaking a held one, or lost with the queue after a press that
    // passed, it would leave the key pressed for the application.
    const bool press_held = std::ranges::any_of(entries_, [&](const Entry& entry) {
        const auto* held = std::get_if<RawKey>(&entry);
        return held != nullptr && held->keycode == key.keycode && !held->released();
    });
    if (key.released() ? !press_held : is_shortcut(key)) {
        return false;
    }
    entries_.emplace_back(key);
    return true;
}

void OutputQueue::reported(const Report& report) {
    if (!focused_) {
        return;
    }
    // The context the fields share may repeat the text of the previous one first.
    if (kept_ && !key_pressed_ && report == kept_->expected && sink_.now() - kept_->since <= kKeepTime) {
        last_output_ = sink_.now();
        sink_.commit(std::exchange(kept_, std::nullopt)->text);
    }
    if (waiting_) {
        if (std::ranges::any_of(reports_, [&](const Report& earlier) {
                return earlier.cursor == report.cursor + erased_ && without_erased(earlier, erased_) == report;
            })) {
            wait_expired();
        }
    }
    if (idle()) {
        reports_.clear();
    }
    reports_.push_back(report);
    if (!report.text.empty() && !std::exchange(reports_text_, true) && waiting_) {
        const auto passed = std::chrono::duration_cast<std::chrono::milliseconds>(sink_.now() - erased_at_);
        sink_.start_wait(std::max(kConfirmLimit - passed, 0ms));
    }
}

void OutputQueue::wait_expired() {
    if (!waiting_) {
        return;
    }
    if (erased_ < std::get<Replacement>(entries_.front()).erasing.count) {
        send_portion();
        return;
    }
    waiting_ = false;
    sink_.stop_wait();
    const auto text = std::move(std::get<Replacement>(entries_.front()).text);
    entries_.pop_front();
    last_output_ = sink_.now();
    sink_.commit(text);
    send();
}

void OutputQueue::pause(bool on) {
    paused_ = on;
    send();
}

void OutputQueue::send_portion() {
    const auto& erasing = std::get<Replacement>(entries_.front()).erasing;
    const auto count = std::min(erasing.count - erased_, kPortion);
    erased_ += count;
    last_output_ = erased_at_ = sink_.now();
    sink_.start_wait(reports_text_ ? kConfirmLimit : erasing.delay);
    sink_.backspaces(count);
}

bool OutputQueue::idle() const {
    return entries_.empty() && !erasing_;
}

std::optional<std::chrono::steady_clock::time_point> OutputQueue::last_output() const {
    return last_output_;
}

void OutputQueue::send() {
    while (!entries_.empty() && !waiting_) {
        const auto* replacement = std::get_if<Replacement>(&entries_.front());
        if (replacement != nullptr && paused_) {
            return;
        }
        last_output_ = sink_.now();
        if (replacement != nullptr) {
            const auto& [erasing, text] = *replacement;
            switch (way_) {
                case EraseWay::InCommit:
                    sink_.commit(std::string(erasing.count, '\x7f') + text);
                    break;
                case EraseWay::Direct:
                    sink_.delete_before(erasing.count);
                    sink_.commit(text);
                    break;
                case EraseWay::BackSpaces:
                    waiting_ = true;
                    erased_ = 0;
                    send_portion();
                    return;
            }
        } else if (const auto* key = std::get_if<RawKey>(&entries_.front())) {
            sink_.send_key(*key);
        } else {
            sink_.commit(std::get<std::string>(entries_.front()));
        }
        entries_.pop_front();
    }
}

}  // namespace punto::ibus
