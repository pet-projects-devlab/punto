// The rules of punto-gnome-setup. `sources` is [[type, id], ...] as in the settings of GNOME, `enabled` and
// `disabled` are the UUIDs of the extensions. Nothing is remembered between the setup and its undo.
const EXTENSION = 'punto@devlab.by';
const PAIRS = [
    [['xkb', 'us'], ['ibus', 'punto-us']],
    [['xkb', 'ru'], ['ibus', 'punto-ru']],
];

function same(a, b) {
    return a[0] === b[0] && a[1] === b[1];
}

// Replaces the sources by the pairs [from, to]; one that would appear twice keeps its first place.
function replaced(sources, pairs) {
    return sources
        .map(source => pairs.find(([from]) => same(source, from))?.[1] ?? source)
        .filter((source, index, all) => all.findIndex(other => same(other, source)) === index);
}

export function setUp({sources, enabled, disabled}) {
    const kept = replaced(sources, PAIRS);
    const missing = PAIRS.map(([, punto]) => punto).filter(punto => !kept.some(source => same(source, punto)));
    return {
        sources: [...kept, ...missing],
        enabled: enabled.includes(EXTENSION) ? enabled : [...enabled, EXTENSION],
        disabled: disabled.filter(uuid => uuid !== EXTENSION),
    };
}

export function undo({sources, enabled, disabled}) {
    return {
        sources: replaced(sources, PAIRS.map(([layout, punto]) => [punto, layout])),
        enabled: enabled.filter(uuid => uuid !== EXTENSION),
        disabled,
    };
}
