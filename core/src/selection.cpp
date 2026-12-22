#include <punto/selection.hpp>

namespace punto {

bool outdates_primary(const KeyInput&) { return false; }
void Selection::focus() {}
void Selection::report(bool, bool) {}
std::optional<SelectionCommand> Selection::request(SelectionAction, const FieldState&, std::optional<Layout>) {
    static_cast<void>(reported_ || reported_text_ || reported_selection_);
    return std::nullopt;
}

}  // namespace punto
