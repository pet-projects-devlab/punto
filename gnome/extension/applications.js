// The excluded programs in the preferences window. An application is {id, snapInstance, name, visible}; other fields
// are kept. `visible` tells whether the desktop shows it in its menus.
import {programName} from './program.js';
import {isListed, sameProgram, withProgram} from './programs.js';

// The name the extension sends to the engine for the windows of the application.
function programOf({id, snapInstance}) {
    return programName({desktopId: id, snapInstance});
}

function applicationOf(name, applications) {
    const matching = applications.filter(application => sameProgram(programOf(application), name));
    const exact = application => programOf(application).toLowerCase() === name.trim().toLowerCase();
    return matching.find(exact) ?? matching.find(application => application.visible) ?? matching[0] ?? null;
}

// One row for each excluded program: its stored name and the installed application, or null.
export function excludedRows(list, applications) {
    const rows = [];
    for (const name of list.filter(entry => entry.trim())) {
        const application = applicationOf(name, applications);
        if (!rows.some(row => sameProgram(row.name, name) || (application && row.application === application)))
            rows.push({name, application});
    }
    return rows;
}

// A new list without every entry that means the program of the row.
export function withoutRow(list, {name, application}) {
    const rest = withProgram(list, name, false);
    return application ? withProgram(rest, programOf(application), false) : rest;
}

// The applications that can still be excluded, sorted by name; `search` is a part of the name.
export function choices(list, applications, search) {
    const part = search.trim().toLowerCase();
    const programs = new Set();
    return applications
        .filter(({visible, name}) => visible && name.toLowerCase().includes(part))
        .sort((a, b) => a.name.localeCompare(b.name))
        .map(application => ({program: programOf(application), application}))
        .filter(({program}) => {
            const offered = program && !programs.has(program) && !isListed(list, program);
            programs.add(program);
            return offered;
        });
}
