#include <punto/layout.hpp>

#include <stdexcept>

namespace punto {

Layout other(Layout layout) noexcept {
    return layout == Layout::Us ? Layout::Ru : Layout::Us;
}

std::string convert(std::string_view /*utf8*/, Layout /*source*/) {
    throw std::logic_error("not implemented");
}

std::optional<Layout> guess_source(std::string_view /*utf8*/) {
    throw std::logic_error("not implemented");
}

}  // namespace punto
