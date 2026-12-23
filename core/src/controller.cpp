#include <punto/controller.hpp>

#include <punto/programs.hpp>

#include <string_view>
#include <utility>

namespace punto {

namespace {

// Delay of the commit after an erasing: the application must have handled it.
constexpr std::chrono::milliseconds kCommitDelay{30};
// Longest text committed at once: hosts and applications refuse or cut longer ones.
constexpr std::size_t kMaxCommitBytes = 1900;

// Length of the first piece of `text` to commit: at most kMaxCommitBytes, ending between characters.
std::size_t piece_length(std::string_view text) {
    if (text.size() <= kMaxCommitBytes) {
        return text.size();
    }
    std::size_t length = kMaxCommitBytes;
    while (length > kMaxCommitBytes - 3 && (static_cast<unsigned char>(text[length]) & 0xC0U) == 0x80U) {
        --length;
    }
    return length;
}

// The action of a selection hotkey.
std::optional<SelectionAction> selection_action(std::optional<Hotkey> hotkey) {
    if (!hotkey) {
        return std::nullopt;
    }
    switch (*hotkey) {
        case Hotkey::ConvertWord:
            return std::nullopt;
        case Hotkey::ConvertSelection:
            return SelectionAction::Convert;
        case Hotkey::InvertCase:
            return SelectionAction::InvertCase;
        case Hotkey::Transliterate:
            return SelectionAction::Transliterate;
        case Hotkey::NumberToWords:
            return SelectionAction::NumberToWords;
    }
    return std::nullopt;
}

}  // namespace

Controller::Controller(Port& port) : port_(port) {}

void Controller::configure(Settings settings) {
    settings_ = std::move(settings);
    selection_.end_undo();
    port_.clear_primary();
    held_code_ = 0;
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
    if (held_code_ != 0 && key.code == held_code_ && key.repeat) {
        return true;  // a held selection hotkey acts once
    }
    held_code_ = 0;
    // A key pressed before the delayed commit gets the converted text in front of it.
    flush_pending_commit();
    if (key.hotkey == Hotkey::ConvertWord) {
        selection_.end_undo();
        convert_word(field);
        return true;
    }
    if (const auto action = selection_action(key.hotkey)) {
        held_code_ = key.code;
        if (key.held.alt && !key.held.ctrl) {
            // An application would open its menu for the lone Alt.
            port_.tap_control(field);
        }
        run_selection_action(field, *action, false);
        return true;
    }
    selection_.key(key.input);
    if (outdates_primary(key.input)) {
        port_.clear_primary();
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
    selection_.end_undo();
    port_.clear_primary();
}

void Controller::focus_in(const FieldId& field) {
    focus_changed(field);
    new_report_ = false;
}

void Controller::focus_out(const FieldId& field) {
    if (field == pending_field_) {
        flush_pending_commit();
    }
    focus_changed(field);
    // A field the focus only passes through may hold no text; the outdated one stays then.
    if (auto report = port_.report(field)) {
        outdated_report_ = std::move(report);
    }
}

void Controller::focus_changed(const FieldId& field) {
    reset();
    selection_.focus();
    if (works_in(field)) {
        port_.clear_primary();
    }
}

void Controller::reset() {
    if (switching_) {
        return;
    }
    session_.reset();
    last_key_text_.clear();
    selection_.end_undo();
}

void Controller::reported(const FieldId& field) {
    const auto report = port_.report(field);
    if (!report) {
        return;
    }
    new_report_ = true;
    pass_report(*report);
}

void Controller::pass_report(const Report& report) {
    // The host may repeat the text of the previous field after this one got the focus.
    if (report.text.empty() || report != outdated_report_) {
        selection_.report(!report.text.empty(), report.cursor != report.anchor);
    }
}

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
    if (command.erase > 0) {
        port_.clear_primary();
    }
    replace_typed(field, command.erase, command.insert, kCommitDelay);
    switch_layout(field, command.switch_to);
}

FieldState Controller::field_state(const FieldId& field) {
    FieldState state;
    state.program = port_.program(field);
    state.password = port_.password(field);
    auto report = port_.report(field);
    // Until this field reports, the host may still hold the text of the previous one. A different text is
    // a report that arrived before the focus; an empty one is taken for that too (a terminal).
    if (report && (new_report_ || report->text.empty() || report != outdated_report_)) {
        pass_report(*report);
        state.text = std::move(report->text);
        state.cursor = report->cursor;
        state.anchor = report->anchor;
    }
    state.primary = port_.primary(field);
    return state;
}

void Controller::run_selection_action(const FieldId& field, SelectionAction action, bool) {
    const auto command =
        selection_.request(action, field_state(field), port_.layout(field), port_.decimal_separator());
    if (!command || command->erase > 0) {
        return;
    }
    commit_text(field, command->insert);
    // The selection is gone, although the host holds the old report until the application sends a new one.
    outdated_report_ = port_.report(field);
    new_report_ = false;
    if (command->switch_to) {
        switch_layout(field, *command->switch_to);
    }
    session_.reset();
    port_.clear_primary();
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
    for (std::string_view rest = text; !rest.empty();) {
        const std::string piece(rest.substr(0, piece_length(rest)));
        rest.remove_prefix(piece.size());
        own_commits_.push_back(piece);
        port_.commit(field, piece);
    }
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
