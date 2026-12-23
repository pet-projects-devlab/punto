#include <punto/controller.hpp>

#include <punto/programs.hpp>

#include <utility>

namespace punto {

namespace {

// Delay of the commit after an erasing: the application must have handled it.
constexpr std::chrono::milliseconds kCommitDelay{30};

}  // namespace

Controller::Controller(Port& port) : port_(port) {}

void Controller::configure(Settings settings) {
    settings_ = std::move(settings);
    // The erasing of a started conversion has already been requested, so its text must follow.
    flush_pending_commit();
    session_.reset();
    last_key_text_.clear();
}

bool Controller::press(const FieldId& field, const KeyPress& key) {
    // Own commits of the previous key were told about right after it, and those of a timer at once;
    // anything still expected now was lost or changed (e.g. by a commit filter).
    own_commits_.clear();
    last_program_ = port_.program(field);
    if (!works_in(field)) {
        return false;
    }
    last_key_text_.clear();
    // A key pressed before the delayed commit gets the converted text in front of it.
    flush_pending_commit();
    if (key.hotkey == Hotkey::ConvertWord) {
        convert_word(field);
        return true;
    }
    return false;
}

void Controller::release(const Modifiers&) {}

void Controller::typed(const FieldId& field, const KeyInput& input) {
    if (!works_in(field)) {
        return;
    }
    session_.key(input);
    last_key_text_ = input.text;
}

void Controller::committed(const FieldId& field, const std::string& text) {
    if (!own_commits_.empty() && own_commits_.front() == text) {
        own_commits_.pop_front();
        return;
    }
    if (!works_in(field)) {
        return;
    }
    if (!last_key_text_.empty() && last_key_text_ == text) {
        last_key_text_.clear();  // the key's own character, committed by the host: already tracked
        return;
    }
    session_.commit(text);
}

void Controller::focus_in(const FieldId& field) {
    focus_changed(field);
}

void Controller::focus_out(const FieldId& field) {
    if (field == pending_field_) {
        flush_pending_commit();
    }
    focus_changed(field);
}

void Controller::focus_changed(const FieldId&) {
    reset();
}

void Controller::reset() {
    if (switching_) {
        return;
    }
    session_.reset();
    last_key_text_.clear();
}

void Controller::reported(const FieldId&) {}

void Controller::timer_expired(Timer timer) {
    if (timer == Timer::Commit) {
        flush_pending_commit();
    }
}

const std::string& Controller::last_program() const {
    return last_program_;
}

bool Controller::works_in(const FieldId& field) {
    return settings_.enabled && !is_listed(settings_.excluded_programs, port_.program(field));
}

void Controller::convert_word(const FieldId& field) {
    const auto current = port_.layout(field);
    if (!current) {
        return;
    }
    const auto command = session_.convert(*current);
    replace_typed(field, command.erase, command.insert, kCommitDelay);
    switch_layout(field, command.switch_to);
}

void Controller::replace_typed(const FieldId& field, std::size_t erase, const std::string& insert,
                               std::chrono::microseconds delay) {
    if (erase > 0) {
        port_.erase(field, erase);
    }
    if (!insert.empty()) {
        pending_field_ = field;
        pending_text_ = insert;
        port_.start_timer(Timer::Commit, delay);
    }
}

void Controller::commit_text(const FieldId& field, const std::string& text) {
    own_commits_.push_back(text);
    port_.commit(field, text);
}

void Controller::flush_pending_commit() {
    port_.stop_timer(Timer::Commit);
    const auto field = std::exchange(pending_field_, {});
    const auto text = std::exchange(pending_text_, {});
    if (!text.empty() && port_.exists(field)) {
        commit_text(field, text);
    }
}

void Controller::switch_layout(const FieldId& field, Layout layout) {
    // Clears the flag even if the adapter throws, so the controller never stays deaf to resets.
    struct Guard {
        bool& flag;
        explicit Guard(bool& f) : flag(f) { flag = true; }
        ~Guard() { flag = false; }
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;
    } guard{switching_};
    port_.switch_layout(field, layout);
}

}  // namespace punto
