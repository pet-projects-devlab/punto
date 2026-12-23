// The rules for the hotkeys in the preferences window: which keys are accepted, how entries are stored and shown.
// How the engine reads entries: ibus/src/hotkeys.cpp.

// The keys of the settings, in the order of the engine.
export const ACTIONS = ['convert-word', 'convert-selection', 'invert-case', 'transliterate', 'number-to-words'];

// The X names of the Russian letters on the keys a to z, without `Cyrillic_`.
const RUSSIAN = 'ef i es ve u a pe er sha o el de softsign te shcha ze shorti ka yeru ie ghe em tse che en ya'.split(' ');
const LATIN = 'abcdefghijklmnopqrstuvwxyz';
const CYRILLIC = 'cyrillic_';

const MODIFIER = /^((Shift|Control|Alt|Super|Meta|Hyper)_.*|Caps_Lock|Num_Lock|Mode_switch|ISO_(?!Left_Tab$).*)$/;
const ACCEPTED_ALONE = /^(Pause|Break|Scroll_Lock|Insert|F([1-9]|[12]\d|3[0-5]))$/;

// The names a modifier can have in an entry, in small letters.
const HELD = {shift: 'shift', control: 'ctrl', ctrl: 'ctrl', primary: 'ctrl', alt: 'alt', super: 'super'};

// The small Latin letter of a key; empty for a key that is no letter.
function letterOf(name) {
    const small = name.toLowerCase();
    if (small.length === 1 && LATIN.includes(small))
        return small;
    return small.startsWith(CYRILLIC) ? LATIN[RUSSIAN.indexOf(small.slice(CYRILLIC.length))] ?? '' : '';
}

function shownKey(name) {
    return letterOf(name).toUpperCase() || (name === 'Break' ? 'Pause' : name.replaceAll('_', ' '));
}

// The text of an entry; the entry itself when it cannot be read.
function shownEntry(entry, isKey) {
    const held = {};
    let name = entry;
    for (let found; (found = /^<([^>]*)>/.exec(name)); name = name.slice(found[0].length)) {
        const modifier = found[1].toLowerCase();
        if (!Object.hasOwn(HELD, modifier))
            return entry;
        held[HELD[modifier]] = true;
    }
    if (!name || name.startsWith('<') || !isKey(name))
        return entry;
    return [held.ctrl && 'Ctrl', held.alt && 'Alt', held.shift && 'Shift', held.super && 'Super', shownKey(name)]
        .filter(part => part).join('+');
}

// The hotkeys of a list of entries as texts, each once. `isKey` tells whether a key has this name.
export function shown(entries, isKey = () => true) {
    return [...new Set(entries.filter(entry => entry).map(entry => shownEntry(entry, isKey)))];
}

// A new list without the entries that are shown as `text`.
export function without(entries, text, isKey = () => true) {
    return entries.filter(entry => shownEntry(entry, isKey) !== text);
}

// The first of the actions with a hotkey that looks like one of `entries`, or null.
function userOf(entries, actions, lists) {
    const texts = shown(entries);
    return actions.find(action => shown(lists[action]).some(text => texts.includes(text))) ?? null;
}

// The names under which a pressed key is stored; empty for a key that is not accepted.
function storedNames(name, ctrl) {
    const letter = letterOf(name);
    if (letter) {
        const russian = RUSSIAN[LATIN.indexOf(letter)];
        // The engine compares only Latin letters without case.
        return [letter, `Cyrillic_${russian}`, `Cyrillic_${russian.toUpperCase()}`];
    }
    if (!ACCEPTED_ALONE.test(name))
        return [];
    // The Pause key sends Break while Ctrl is held.
    return name === 'Break' || (name === 'Pause' && ctrl) ? ['Pause', 'Break'] : [name];
}

// What a pressed key means for an action. `name` comes from Gdk.keyval_name(), `lists` holds the entries of all actions.
// Null for a modifier: wait on. Otherwise {entries} to add, or {refused: 'key' | 'modifier' | 'used', by: action}.
export function recorded(action, name, {ctrl, alt, shift, super: isSuper}, lists) {
    if (MODIFIER.test(name ?? ''))
        return null;
    const names = storedNames(name ?? '', ctrl);
    const shortcut = ctrl || alt || isSuper;
    if (!names.length || (letterOf(name) && !shortcut))
        return {refused: 'key'};
    // The word is erased while the hotkey may still be held.
    if (action === 'convert-word' && shortcut)
        return {refused: 'modifier'};
    const held = `${ctrl ? '<Control>' : ''}${alt ? '<Alt>' : ''}${shift ? '<Shift>' : ''}${isSuper ? '<Super>' : ''}`;
    const entries = names.map(each => held + each);
    const by = userOf(entries, ACTIONS, lists);
    return by ? {refused: 'used', by} : {entries};
}

// Whether a reset of the action would change something, and the other action that uses a default hotkey, if any.
export function resetState(action, lists, defaults) {
    const sorted = entries => JSON.stringify([...entries].sort());
    const offered = sorted(lists[action]) !== sorted(defaults[action]);
    const others = ACTIONS.filter(each => each !== action);
    return {offered, usedBy: offered ? userOf(defaults[action], others, lists) : null};
}
