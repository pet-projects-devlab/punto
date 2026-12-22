#include <punto/selection.hpp>

#include <punto/text_transform.hpp>

#include "keys.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <utility>

namespace punto {

namespace {

// Applications cut a longer text they report (to about 4000 bytes); a selection that reaches an end of
// such a text may be longer than what is reported.
constexpr std::size_t kMaybeCutBytes = 3900;

// Byte position of the code point number `index` in `text`; the end of the text when there are fewer.
std::size_t byte_position(std::string_view text, std::size_t index) noexcept {
    std::size_t pos = 0;
    for (; index > 0 && pos < text.size(); --index) {
        pos += detail::decode(text, pos).length;
    }
    return pos;
}

// Carriage return with line feed becomes one line feed: one line break is one BackSpace on undo.
std::string with_line_feeds(std::string text) {
    for (auto pos = text.find("\r\n"); pos != std::string::npos; pos = text.find("\r\n", pos)) {
        text.erase(pos, 1);
    }
    return text;
}

bool is_copy_letter(std::uint32_t keysym) noexcept {
    return keysym == 'c' || keysym == 'C' || keysym == 0x6D3 || keysym == 0x6F3;  // Cyrillic es: 0x6D3, 0x6F3
}

}  // namespace

bool outdates_primary(const KeyInput& input) {
    const bool copy = input.ctrl && !input.alt && !input.super && is_copy_letter(input.keysym);
    return !copy && !detail::is_modifier_or_lock(input.keysym);
}

void Selection::focus() {
    reported_ = false;
    reported_text_ = false;
    reported_selection_ = false;
}

void Selection::report(bool has_text, bool has_selection) {
    reported_ = true;
    reported_text_ = reported_text_ || has_text;
    reported_selection_ = reported_selection_ || has_selection;
}

void Selection::key(const KeyInput&) {}

void Selection::end_undo() {}

std::string Selection::selected_text(const FieldState& field) const {
    if (field.password) {
        return {};
    }
    const std::string_view text = field.text;
    const auto begin = byte_position(text, std::min(field.cursor, field.anchor));
    const auto end = byte_position(text, std::max(field.cursor, field.anchor));
    if (begin != end) {
        const bool maybe_cut = text.size() > kMaybeCutBytes && (begin == 0 || end == text.size());
        return maybe_cut ? std::string{} : std::string(text.substr(begin, end - begin));
    }
    // A field that has reported only empty text is a terminal: inserting there replaces nothing.
    if (reported_ && !reported_text_) {
        return {};
    }
    // A field that reports selections would have reported this one, unless it goes over several lines.
    if (reported_selection_ && field.primary.find('\n') == std::string::npos) {
        return {};
    }
    return field.primary;
}

std::optional<SelectionCommand> Selection::request(SelectionAction action, const FieldState& field,
                                                   std::optional<Layout> current) {
    const auto selected = with_line_feeds(selected_text(field));
    switch (action) {
        case SelectionAction::Convert: {
            if (!current) {
                return std::nullopt;
            }
            const auto source = guess_source(selected).value_or(*current);
            return replace(selected, convert(selected, source), other(source));
        }
        case SelectionAction::InvertCase:
            return replace(selected, invert_case(selected), std::nullopt);
        case SelectionAction::Transliterate:
            return replace(selected, transliterate(selected), std::nullopt);
    }
    return std::nullopt;
}

std::optional<SelectionCommand> Selection::replace(const std::string& original, std::string result,
                                                   std::optional<Layout> switch_to) {
    if (result.empty() || result == original) {
        return std::nullopt;
    }
    return SelectionCommand{0, std::move(result), switch_to};
}

}  // namespace punto
