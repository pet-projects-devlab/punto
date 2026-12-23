import {programName} from '../extension/program.js';
import {texts} from '../extension/texts.js';
import {view} from '../extension/view.js';
import {equal, test} from './harness.js';

test('Names of programs', () => {
    equal(programName({desktopId: 'org.gnome.TextEditor.desktop', gtkAppId: 'org.gnome.TextEditor'}),
        'org.gnome.TextEditor', 'desktop file');
    equal(programName({desktopId: 'firefox_firefox.desktop', snapInstance: 'firefox', wmClass: 'firefox_firefox'}),
        'firefox', 'snap');
    equal(programName({gtkAppId: 'com.rastersoft.ding', wmClass: 'gjs'}), 'com.rastersoft.ding', 'GTK application');
    equal(programName({desktopId: undefined, snapInstance: null, gtkAppId: null, wmClass: 'Gimp'}), 'Gimp', 'WM class');
    equal(programName({}), '', 'no focused window');
    // The Shell gives null for everything a window does not have.
    equal(programName({desktopId: undefined, snapInstance: null, gtkAppId: null, wmClass: null}), '', 'nameless window');
});

test('Texts follow the first system language', () => {
    equal(texts(['ru_RU.UTF-8', 'ru_RU', 'ru', 'C']).enabled, 'Включено', 'Russian');
    equal(texts(['de_DE.UTF-8', 'de', 'ru_RU.UTF-8', 'ru', 'C']).enabled, 'Enabled', 'German, then Russian');
    equal(texts(['C']).enabled, 'Enabled', 'C');
    equal(texts(['ru@cyrillic']).enabled, 'Включено', 'modifier');
    equal(Object.keys(texts(['ru'])), Object.keys(texts(['C'])), 'keys of both languages');
});

const COMPLETE = {settings: true, enabled: true, running: true, sourcesMissing: false};

test('State of the indicator', () => {
    const state = changed => {
        const {bright, switchOn} = view({...COMPLETE, ...changed});
        return {bright, switchOn};
    };
    equal(state({}), {bright: true, switchOn: true}, 'on');
    equal(state({enabled: false}), {bright: false, switchOn: false}, 'off');
    equal(state({running: false}), {bright: false, switchOn: true}, 'no engine');
});

test('Hint for the missing part', () => {
    const state = changed => {
        const {hint, switchUsable} = view({...COMPLETE, ...changed});
        return {hint, switchUsable};
    };
    equal(state({settings: false, sourcesMissing: true, running: false}),
        {hint: 'noSettings', switchUsable: false}, 'settings come first');
    equal(state({sourcesMissing: true, running: false}), {hint: 'noSources', switchUsable: true}, 'sources');
    equal(state({running: false}), {hint: 'noEngine', switchUsable: true}, 'engine');
    equal(state({}), {hint: null, switchUsable: true}, 'nothing');
    for (const hint of ['noSettings', 'noSources', 'noEngine'])
        equal(typeof texts(['C'])[hint], 'string', hint);
});
