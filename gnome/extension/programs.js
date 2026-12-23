// The rule of core/src/programs.cpp, repeated here so that the menu works without the engine. The tests of both
// have the same cases.

// Outer blanks and the case of Latin letters do not matter.
function normal(name) {
    return name.replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, '').replace(/[A-Z]/g, letter => letter.toLowerCase());
}

// The last part of a dotted name of three or more parts, none of them empty; empty for any other name.
function lastPart(name) {
    const parts = name.split('.');
    return parts.length >= 3 && parts.every(part => part) ? parts.at(-1) : '';
}

// Whether two names mean the same program, e.g. `org.kde.kate` and `kate`.
export function sameProgram(a, b) {
    [a, b] = [normal(a), normal(b)];
    if (!a || !b)
        return false;
    if (a === b)
        return true;
    // Two different dotted names are two programs.
    const [lastOfA, lastOfB] = [lastPart(a), lastPart(b)];
    return !lastOfA !== !lastOfB && (lastOfA || a) === (lastOfB || b);
}

export function isListed(list, name) {
    return list.some(entry => sameProgram(entry, name));
}

// A new list that holds the program, or no entry that means it.
export function withProgram(list, name, on) {
    if (!on)
        return list.filter(entry => !sameProgram(entry, name));
    return isListed(list, name) ? [...list] : [...list, name];
}
