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
    settings: 'Settings',
    hotkeys: 'Hotkeys',
    hotkeysHint: 'The same hotkey again restores the original text',
    // By the keys of the settings.
    actions: {
        'convert-word': 'Convert last word',
        'convert-selection': 'Convert selection',
        'invert-case': 'Change case of selection',
        'transliterate': 'Transliterate selection',
        'number-to-words': 'Number to words',
    },
    off: 'Off',
    addHotkey: 'Add hotkey',
    remove: name => `Remove ${name}`,
    reset: 'Reset to default',
    press: 'Press the hotkey',
    pressHint: 'Esc cancels. Hotkeys of GNOME itself cannot be used.',
    // By the reason hotkeys.js tells.
    keyRefusals: {
        key: 'Use Pause, Scroll Lock, Insert, F1–F35, or a letter with Ctrl, Alt or Super',
        modifier: 'Ctrl, Alt and Super cannot be used for the last word',
        used: action => `Already used: ${action}`,
    },
    excluded: 'Do not work in these programs',
    addProgram: 'Add program',
    search: 'Search',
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
    settings: 'Настройки',
    hotkeys: 'Горячие клавиши',
    hotkeysHint: 'Повторное нажатие возвращает исходный текст',
    actions: {
        'convert-word': 'Исправить последнее слово',
        'convert-selection': 'Исправить выделенный текст',
        'invert-case': 'Сменить регистр выделенного текста',
        'transliterate': 'Транслитерация выделенного текста',
        'number-to-words': 'Число прописью',
    },
    off: 'Выключено',
    addHotkey: 'Добавить клавишу',
    remove: name => `Удалить ${name}`,
    reset: 'Вернуть по умолчанию',
    press: 'Нажмите сочетание клавиш',
    pressHint: 'Esc — отмена. Сочетания, занятые самим GNOME, использовать нельзя.',
    keyRefusals: {
        key: 'Подходят Pause, Scroll Lock, Insert, F1–F35 или буква с Ctrl, Alt или Super',
        modifier: 'Для последнего слова нельзя использовать Ctrl, Alt и Super',
        used: action => `Уже используется: ${action}`,
    },
    excluded: 'Не работать в этих программах',
    addProgram: 'Добавить программу',
    search: 'Поиск',
};

// `languages` as from GLib.get_language_names(). Only the first one counts, as in the tray program.
export function texts(languages) {
    return languages[0]?.split(/[_.@]/)[0] === 'ru' ? RUSSIAN : ENGLISH;
}
