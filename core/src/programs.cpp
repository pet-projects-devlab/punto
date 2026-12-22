#include <punto/programs.hpp>

namespace punto {

bool same_program(std::string_view, std::string_view) { return false; }

bool is_listed(const std::vector<std::string>&, std::string_view) { return false; }

}  // namespace punto
