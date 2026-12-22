#pragma once

#include <string>
#include <string_view>

namespace punto {

// Both functions work on basic Latin and Russian letters; every other character and invalid UTF-8
// bytes are copied unchanged.

// Inverts the case of every letter: lower-case becomes upper-case and the other way round.
std::string invert_case(std::string_view utf8);

// Transliterates between Russian and Latin letters, keeping the case: to Latin when the text has at
// least as many Russian as Latin letters, otherwise to Russian. Letters already in the target alphabet
// are kept. The way to Russian is best effort: the dropped hard and soft signs are not restored.
std::string transliterate(std::string_view utf8);

}  // namespace punto
