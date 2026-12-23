export const ACTIONS = ['convert-word', 'convert-selection', 'invert-case', 'transliterate', 'number-to-words'];

export function recorded(_action, _name, _held, _lists) {
    return {entries: []};
}

export function shown(_entries) {
    return [];
}

export function without(entries, _text) {
    return [...entries];
}

export function resetState(_action, _lists, _defaults) {
    return {offered: false, usedBy: null};
}
