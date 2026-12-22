#include "program_title.hpp"

#include <QFile>
#include <QStandardPaths>
#include <QStringList>

namespace punto::tray {

namespace {

// The name in the application menu entry of `program`; empty without an entry or a name in it.
QString entry_name(const QString& program, Language language) {
    if (program.contains(QLatin1Char('/'))) {
        return {};
    }
    QFile file(QStandardPaths::locate(QStandardPaths::ApplicationsLocation,
                                      program + QStringLiteral(".desktop")));
    if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QString name;
    QString russianName;
    bool inEntry = false;
    while (!file.atEnd()) {
        const auto line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            inEntry = line == QStringLiteral("[Desktop Entry]");
            continue;
        }
        const auto equals = line.indexOf(QLatin1Char('='));
        if (!inEntry || equals < 0) {
            continue;
        }
        const auto key = line.left(equals).trimmed();
        if (key == QStringLiteral("Name")) {
            name = line.mid(equals + 1).trimmed();
        } else if (key == QStringLiteral("Name[ru]")) {
            russianName = line.mid(equals + 1).trimmed();
        }
    }
    return language == Language::Russian && !russianName.isEmpty() ? russianName : name;
}

}  // namespace

QString program_title(const QString& program, Language language) {
    if (const auto name = entry_name(program, language); !name.isEmpty()) {
        return name;
    }
    const auto parts = program.split(QLatin1Char('.'));
    return parts.size() >= 3 && !parts.contains(QString()) ? parts.last() : program;
}

}  // namespace punto::tray
