import {isListed} from './programs.js';

// What the indicator shows; `hint` is a key of the texts or null. `program` is that of the focused window, `desktop`
// tells that this is the one with the desktop icons. `exception` is the switch for the program, null to hide it.
export function view({
    settings, enabled, running, sourcesMissing, program = '', programLabel = '', desktop = false, excluded = [],
}) {
    let hint = null;
    if (!settings)
        hint = 'noSettings';
    else if (sourcesMissing)
        hint = 'noSources';
    else if (!running)
        hint = 'noEngine';
    const exception = settings && program && !desktop
        ? {on: isListed(excluded, program), label: programLabel || program} : null;
    return {bright: enabled && running, switchOn: enabled, switchUsable: settings, hint, exception};
}
