#include "texts.hpp"

namespace punto::tray {

Language language_for(const QStringList&) { return Language::English; }

const Texts& texts(Language) {
    static const Texts none;
    return none;
}

}  // namespace punto::tray
