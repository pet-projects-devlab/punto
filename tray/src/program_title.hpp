#pragma once

#include "texts.hpp"

#include <QString>

namespace punto::tray {

// The name of `program` for people: from its application menu entry, else the last part of a dotted name
// (`org.kde.kate`), else the name itself.
QString program_title(const QString& program, Language language);

}  // namespace punto::tray
