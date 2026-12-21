#include <punto/last_word.hpp>

#include <stdexcept>

namespace punto {

void LastWord::type(std::string_view /*utf8*/) {}

void LastWord::backspace() {}

void LastWord::reset() {}

std::optional<Replacement> LastWord::convert(Layout /*current*/) {
    throw std::logic_error("not implemented");
}

}  // namespace punto
