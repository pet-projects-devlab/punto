// What the indicator shows; `hint` is a key of the texts or null.
export function view({settings, enabled, running, sourcesMissing}) {
    let hint = null;
    if (!settings)
        hint = 'noSettings';
    else if (sourcesMissing)
        hint = 'noSources';
    else if (!running)
        hint = 'noEngine';
    return {bright: enabled && running, switchOn: enabled, switchUsable: settings, hint};
}
