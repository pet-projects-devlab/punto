#include <punto/programs.hpp>

#include <algorithm>
#include <cstddef>

namespace punto {

namespace {

std::string_view trimmed(std::string_view name) {
    constexpr std::string_view kBlanks = " \t\r\n";
    const auto first = name.find_first_not_of(kBlanks);
    if (first == std::string_view::npos) {
        return {};
    }
    return name.substr(first, name.find_last_not_of(kBlanks) - first + 1);
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool equal(std::string_view a, std::string_view b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](char x, char y) { return lower(x) == lower(y); });
}

// The last part of a dotted name: three or more parts, none of them empty. Empty for any other name.
std::string_view last_part(std::string_view name) {
    std::size_t dots = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= name.size(); ++i) {
        if (i < name.size() && name[i] != '.') {
            continue;
        }
        if (i == start) {
            return {};
        }
        if (i < name.size()) {
            ++dots;
            start = i + 1;
        }
    }
    return dots >= 2 ? name.substr(start) : std::string_view{};
}

}  // namespace

bool same_program(std::string_view a, std::string_view b) {
    a = trimmed(a);
    b = trimmed(b);
    if (a.empty() || b.empty()) {
        return false;
    }
    if (equal(a, b)) {
        return true;
    }
    const auto lastOfA = last_part(a);
    const auto lastOfB = last_part(b);
    // Two different dotted names are two programs.
    if (lastOfA.empty() == lastOfB.empty()) {
        return false;
    }
    return lastOfA.empty() ? equal(a, lastOfB) : equal(lastOfA, b);
}

bool is_listed(const std::vector<std::string>& list, std::string_view program) {
    return std::any_of(list.begin(), list.end(),
                       [&](const std::string& entry) { return same_program(entry, program); });
}

}  // namespace punto
