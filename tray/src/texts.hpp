#pragma once

#include <QString>
#include <QStringList>

namespace punto::tray {

enum class Language { English, Russian };

struct Texts {
    QString enabled;
    QString exclude;  // %1 is the program
    QString excludeUnknown;
    QString settings;
    QString quit;
    QString tooltipOn;
    QString tooltipOff;
    QString tooltipUnavailable;
};

// Russian when it is the first language of the system settings (`QLocale::uiLanguages()`), else English.
Language language_for(const QStringList& uiLanguages);

const Texts& texts(Language language);

}  // namespace punto::tray
