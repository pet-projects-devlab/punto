const ENGLISH = {
    enabled: 'Enabled',
    noSettings: 'The Punto settings are not installed',
    noSources: 'Add the input sources Punto English and Punto Russian in Settings',
    noEngine: 'The Punto engine is not running',
};

const RUSSIAN = {
    enabled: 'Включено',
    noSettings: 'Настройки Punto не установлены',
    noSources: 'Добавьте в Настройках источники ввода Punto English и Punto Russian',
    noEngine: 'Движок Punto не запущен',
};

// `languages` as from GLib.get_language_names(). Only the first one counts, as in the tray program.
export function texts(languages) {
    return languages[0]?.split(/[_.@]/)[0] === 'ru' ? RUSSIAN : ENGLISH;
}
