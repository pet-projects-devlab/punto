#pragma once

#include <array>

namespace punto::detail {

// One key of the table: the characters on its plain and Shift levels in the US layout (xkb `us`)
// and in the Russian layout (xkb `ru`, default `winkeys` variant).
struct Key {
    char32_t us_plain;
    char32_t us_shift;
    char32_t ru_plain;
    char32_t ru_shift;
};

// TLDE, AE01-AE12, AD01-AD12, AC01-AC11, AB01-AB10, BKSL: 47 keys.
inline constexpr std::array<Key, 47> key_table{{
    {U'`', U'~', U'ё', U'Ё'},    // TLDE
    {U'1', U'!', U'1', U'!'},    // AE01
    {U'2', U'@', U'2', U'"'},    // AE02
    {U'3', U'#', U'3', U'№'},    // AE03
    {U'4', U'$', U'4', U';'},    // AE04
    {U'5', U'%', U'5', U'%'},    // AE05
    {U'6', U'^', U'6', U':'},    // AE06
    {U'7', U'&', U'7', U'?'},    // AE07
    {U'8', U'*', U'8', U'*'},    // AE08
    {U'9', U'(', U'9', U'('},    // AE09
    {U'0', U')', U'0', U')'},    // AE10
    {U'-', U'_', U'-', U'_'},    // AE11
    {U'=', U'+', U'=', U'+'},    // AE12
    {U'q', U'Q', U'й', U'Й'},    // AD01
    {U'w', U'W', U'ц', U'Ц'},    // AD02
    {U'e', U'E', U'у', U'У'},    // AD03
    {U'r', U'R', U'к', U'К'},    // AD04
    {U't', U'T', U'е', U'Е'},    // AD05
    {U'y', U'Y', U'н', U'Н'},    // AD06
    {U'u', U'U', U'г', U'Г'},    // AD07
    {U'i', U'I', U'ш', U'Ш'},    // AD08
    {U'o', U'O', U'щ', U'Щ'},    // AD09
    {U'p', U'P', U'з', U'З'},    // AD10
    {U'[', U'{', U'х', U'Х'},    // AD11
    {U']', U'}', U'ъ', U'Ъ'},    // AD12
    {U'a', U'A', U'ф', U'Ф'},    // AC01
    {U's', U'S', U'ы', U'Ы'},    // AC02
    {U'd', U'D', U'в', U'В'},    // AC03
    {U'f', U'F', U'а', U'А'},    // AC04
    {U'g', U'G', U'п', U'П'},    // AC05
    {U'h', U'H', U'р', U'Р'},    // AC06
    {U'j', U'J', U'о', U'О'},    // AC07
    {U'k', U'K', U'л', U'Л'},    // AC08
    {U'l', U'L', U'д', U'Д'},    // AC09
    {U';', U':', U'ж', U'Ж'},    // AC10
    {U'\'', U'"', U'э', U'Э'},   // AC11
    {U'z', U'Z', U'я', U'Я'},    // AB01
    {U'x', U'X', U'ч', U'Ч'},    // AB02
    {U'c', U'C', U'с', U'С'},    // AB03
    {U'v', U'V', U'м', U'М'},    // AB04
    {U'b', U'B', U'и', U'И'},    // AB05
    {U'n', U'N', U'т', U'Т'},    // AB06
    {U'm', U'M', U'ь', U'Ь'},    // AB07
    {U',', U'<', U'б', U'Б'},    // AB08
    {U'.', U'>', U'ю', U'Ю'},    // AB09
    {U'/', U'?', U'.', U','},    // AB10
    {U'\\', U'|', U'\\', U'/'},  // BKSL
}};

}  // namespace punto::detail
