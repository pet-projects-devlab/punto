// The input sources of the Shell; `manager` is its InputSourceManager.
const ENGINES = ['punto-us', 'punto-ru'];

function isPunto(source) {
    return source?.type === 'ibus' && ENGINES.includes(source.id);
}

function find(manager, engine) {
    return Object.values(manager.inputSources).find(source => isPunto(source) && source.id === engine);
}

// Makes the source of `engine` current, as a choice of the user.
export function switchTo(manager, engine) {
    const current = manager.currentSource;
    if (isPunto(current) && current.id !== engine)
        find(manager, engine)?.activate(true);
}

// Activates the current source again, which starts its engine; false when it is not one of Punto.
export function reactivate(manager) {
    const current = manager.currentSource;
    if (!isPunto(current))
        return false;
    current.activate(false);
    return true;
}

// Whether the current source is one of Punto.
export function active(manager) {
    return isPunto(manager.currentSource);
}

export function missing(manager) {
    return ENGINES.some(engine => !find(manager, engine));
}
