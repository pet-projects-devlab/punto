#include "texts.hpp"

namespace punto::tray {

Language language_for(const QStringList& uiLanguages) {
    const auto first = uiLanguages.value(0);
    return first == QStringLiteral("ru") || first.startsWith(QStringLiteral("ru-")) ? Language::Russian
                                                                                   : Language::English;
}

const Texts& texts(Language language) {
    static const Texts english{
        QStringLiteral("Enabled"),
        QStringLiteral("Settings…"),
        QStringLiteral("Quit"),
        QStringLiteral("Punto is on"),
        QStringLiteral("Punto is off"),
        QStringLiteral("Punto is unavailable: Fcitx5 is not running or has no Punto addon"),
    };
    static const Texts russian{
        QStringLiteral("Включено"),
        QStringLiteral("Настройки…"),
        QStringLiteral("Выход"),
        QStringLiteral("Punto включён"),
        QStringLiteral("Punto выключен"),
        QStringLiteral("Punto недоступен: Fcitx5 не запущен или в нём нет дополнения Punto"),
    };
    return language == Language::Russian ? russian : english;
}

}  // namespace punto::tray
