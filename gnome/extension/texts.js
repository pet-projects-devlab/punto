const ENGLISH = {
    enabled: 'Enabled',
    noSettings: 'The Punto settings are not installed',
    noSources: 'Add the input sources Punto English and Punto Russian in Settings',
    noEngine: 'The Punto engine is not running',
    exception: name => `Do not work in ${name}`,
    // By the reason the engine tells.
    refusals: {
        'program': 'Punto cannot change selected text in this program',
        'too-long': 'The text is too long for Punto',
        'no-answer': 'The program did not answer Punto',
    },
};

const RUSSIAN = {
    enabled: 'Включено',
    noSettings: 'Настройки Punto не установлены',
    noSources: 'Добавьте в Настройках источники ввода Punto English и Punto Russian',
    noEngine: 'Движок Punto не запущен',
    exception: name => `Не работать в ${name}`,
    refusals: {
        'program': 'В этой программе Punto не может изменить выделенный текст',
        'too-long': 'Текст слишком длинный для Punto',
        'no-answer': 'Программа не ответила Punto',
    },
};

// `languages` as from GLib.get_language_names(). Only the first one counts, as in the tray program.
export function texts(languages) {
    return languages[0]?.split(/[_.@]/)[0] === 'ru' ? RUSSIAN : ENGLISH;
}
