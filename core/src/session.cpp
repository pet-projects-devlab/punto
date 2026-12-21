#include <punto/session.hpp>

#include <stdexcept>

namespace punto {

void Session::key(const KeyInput& /*input*/) {}

void Session::commit(std::string_view /*utf8*/) {}

void Session::reset() {}

Command Session::convert(Layout /*current*/) {
    throw std::logic_error("not implemented");
}

}  // namespace punto
