import {choices, excludedRows, withoutRow} from '../extension/applications.js';
import {ACTIONS} from '../extension/hotkeys.js';
import {programName} from '../extension/program.js';
import {isListed, sameProgram, withProgram} from '../extension/programs.js';
import {Reviver} from '../extension/reviver.js';
import {missing, reactivate, switchTo} from '../extension/sources.js';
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

// The cases of core/tests/programs_test.cpp: both sides must agree.
test('Names match as in the engine', () => {
    for (const [a, b, same] of [
        ['firefox', ' Firefox ', true],
        ['org.mozilla.firefox', 'firefox', true],
        ['kate', '\tKATE ', true],
        [' org.kde.Kate ', 'kate', true],
        ['org.kde.konsole', 'org.kde.konsole', true],
        ['org.kde.konsole', 'com.example.konsole', false],
        ['kate', 'kate-beta', false],
        ['bin', 'soffice.bin', false],
        ['kate', 'org..kate', false],
        ['kate', '.org.kate', false],
        ['', '', false],
        [' ', '  ', false],
        ['Правка', 'правка', false],
    ]) {
        equal(sameProgram(a, b), same, `'${a}' and '${b}'`);
        equal(sameProgram(b, a), same, `'${b}' and '${a}'`);
    }
    equal(isListed(['', '  ', 'kate'], 'org.kde.kate'), true, 'listed');
    equal(isListed(['', '  ', 'kate'], ''), false, 'blank name listed');
});

test('Switch adds and removes the program', () => {
    const list = ['kate', 'Firefox', 'org.mozilla.firefox'];
    const without = withProgram(list, 'firefox', false);
    equal(without, ['kate'], 'off');
    equal(withProgram(without, 'firefox', true), ['kate', 'firefox'], 'on');
    equal(withProgram(['Firefox'], 'firefox', true), ['Firefox'], 'on twice');
    equal(list.length, 3, 'the list itself');
});

test('State of the exception switch', () => {
    const state = changed => view({
        ...COMPLETE, program: 'firefox', programLabel: 'Firefox', excluded: [], ...changed,
    }).exception;
    equal(state({}), {on: false, label: 'Firefox'}, 'not listed');
    equal(state({excluded: ['org.mozilla.Firefox']}), {on: true, label: 'Firefox'}, 'listed');
    equal(state({programLabel: ''}), {on: false, label: 'firefox'}, 'application without a name');
    equal(state({program: ''}), null, 'no program');
    equal(state({settings: false}), null, 'no settings');
    equal(state({desktop: true}), null, 'desktop icons');
    equal(texts(['C']).exception('Firefox'), 'Do not work in Firefox', 'English text');
    equal(texts(['ru']).exception('Firefox'), 'Не работать в Firefox', 'Russian text');
    // The exception does not dim the icon.
    equal(view({...COMPLETE, program: 'firefox', excluded: ['firefox']}).bright, true, 'bright');
});

test('Refusals have texts in both languages', () => {
    const all = language => ['program', 'too-long', 'no-answer', 'other'].map(
        reason => texts([language]).refusals?.[reason] ?? null);
    equal(all('C'), ['Punto cannot change selected text in this program', 'The text is too long for Punto',
        'The program did not answer Punto', null], 'English');
    equal(all('ru'), ['В этой программе Punto не может изменить выделенный текст', 'Текст слишком длинный для Punto',
        'Программа не ответила Punto', null], 'Russian');
});

const FIREFOX = {id: 'firefox_firefox.desktop', snapInstance: 'firefox', name: 'Firefox', visible: true, icon: 'kept'};
const EDITOR = {id: 'org.gnome.TextEditor.desktop', snapInstance: null, name: 'Text Editor', visible: true};
const FILES = {id: 'org.gnome.Nautilus.desktop', snapInstance: null, name: 'Files', visible: true};
const HIDDEN = {id: 'org.gnome.Hidden.desktop', snapInstance: null, name: 'Edit nothing', visible: false};

test('Excluded programs are shown by application', () => {
    const list = ['org.mozilla.firefox', 'Firefox', 'kate', ' '];
    const rows = excludedRows(list, [EDITOR, FIREFOX]);
    equal(rows, [{name: 'org.mozilla.firefox', application: FIREFOX}, {name: 'kate', application: null}], 'rows');
    equal(withoutRow(list, rows[0]), ['kate', ' '], 'without Firefox');
    equal(withoutRow(list, rows[1]), ['org.mozilla.firefox', 'Firefox', ' '], 'without kate');
    // Two names that differ from each other, but both mean the application.
    const both = ['org.mozilla.firefox', 'com.example.firefox'];
    const one = excludedRows(both, [FIREFOX]);
    equal(one.length, 1, 'rows of one application');
    equal(withoutRow(both, one[0]), [], 'without the application');
    // An application with this very name comes before one with a similar name.
    const flatpak = {...FIREFOX, id: 'org.mozilla.firefox.desktop', snapInstance: null};
    equal(excludedRows(['org.mozilla.firefox'], [FIREFOX, flatpak])[0].application.id, flatpak.id, 'exact name');
});

test('Applications that can be chosen', () => {
    const names = (applications, search = '') => choices(['org.gnome.Nautilus'], applications, search)
        .map(({program, application}) => [program, application.name]);
    const all = [EDITOR, FIREFOX, FILES, HIDDEN];
    equal(names(all), [['firefox', 'Firefox'], ['org.gnome.TextEditor', 'Text Editor']], 'all');
    equal(names(all, 'EDIT'), [['org.gnome.TextEditor', 'Text Editor']], 'search');
    equal(names([{...FIREFOX, id: 'firefox_private.desktop', name: 'Firefox private'}, FIREFOX]),
        [['firefox', 'Firefox']], 'two applications with one program name');
});

test('Texts of the window in both languages', () => {
    const [russian, english] = [texts(['ru_RU.UTF-8']), texts(['C'])];
    equal(russian.actions?.['convert-word'], 'Исправить последнее слово', 'Russian action');
    equal(english.actions?.['convert-word'], 'Convert last word', 'English action');
    for (const [language, all] of [['Russian', russian], ['English', english]]) {
        equal(Object.keys(all.actions), ACTIONS, `${language} actions`);
        for (const key of ['settings', 'hotkeys', 'hotkeysHint', 'off', 'addHotkey', 'reset', 'press', 'pressHint',
            'excluded', 'addProgram', 'search'])
            equal(typeof all[key], 'string', `${language} ${key}`);
        equal([typeof all.keyRefusals.key, typeof all.keyRefusals.modifier], ['string', 'string'], `${language} refusals`);
    }
    for (const key of Object.keys(english).filter(each => typeof english[each] === 'string'))
        equal(russian[key] !== english[key], true, `${key} is translated`);
    equal([russian.remove('F9'), english.remove('F9')], ['Удалить F9', 'Remove F9'], 'remove');
    equal([russian.keyRefusals.used('X'), english.keyRefusals.used('X')], ['Уже используется: X', 'Already used: X'], 'used');
});

// The part of the InputSourceManager of the Shell that the extension uses.
class Manager {
    constructor(current, ...ids) {
        this.activations = [];
        this.inputSources = {};
        ids.forEach((id, index) => {
            const source = {type: id === 'us' ? 'xkb' : 'ibus', id};
            source.activate = interactive => {
                this.activations.push([id, interactive]);
                this.currentSource = source;
            };
            this.inputSources[index] = source;
        });
        this.currentSource = Object.values(this.inputSources).find(({id}) => id === current) ?? null;
    }
}

test('Requested source becomes active', () => {
    const manager = new Manager('punto-us', 'us', 'punto-us', 'punto-ru');
    switchTo(manager, 'punto-ru');
    equal(manager.activations, [['punto-ru', true]], 'activations');
    equal(missing(manager), false, 'missing');
});

test('Request that does not apply is ignored', () => {
    for (const [what, manager, engine] of [
        ['not among the sources', new Manager('punto-us', 'punto-us', 'us'), 'punto-ru'],
        ['current already', new Manager('punto-ru', 'punto-us', 'punto-ru'), 'punto-ru'],
        ['another source is current', new Manager('us', 'us', 'punto-us', 'punto-ru'), 'punto-ru'],
        ['not an engine of Punto', new Manager('punto-us', 'us', 'punto-us', 'punto-ru'), 'us'],
        ['the Shell reloads the sources', new Manager(null, 'punto-us', 'punto-ru'), 'punto-ru'],
    ]) {
        switchTo(manager, engine);
        equal(manager.activations, [], what);
    }
    equal(missing(new Manager('punto-us', 'punto-us', 'us')), true, 'punto-ru is missing');
    equal(missing(new Manager(null)), true, 'no sources');
});

// Time that passes only on request.
class Clock {
    time = 100000;
    waits = [];

    now() {
        return this.time;
    }

    after(ms, done) {
        const wait = {at: this.time + ms, done};
        this.waits.push(wait);
        return () => {
            this.waits = this.waits.filter(each => each !== wait);
        };
    }

    pass(ms) {
        const end = this.time + ms;
        for (;;) {
            const next = this.waits.filter(wait => wait.at <= end).sort((a, b) => a.at - b.at)[0];
            if (!next)
                break;
            this.time = next.at;
            this.waits = this.waits.filter(each => each !== next);
            next.done();
        }
        this.time = end;
    }
}

function revived(manager) {
    const clock = new Clock();
    return {clock, reviver: new Reviver(() => reactivate(manager), clock)};
}

test('Current source is activated again', () => {
    const manager = new Manager('punto-ru', 'punto-us', 'punto-ru');
    const {clock, reviver} = revived(manager);
    reviver.running(false);
    clock.pass(60000);
    equal(manager.activations, [], 'an engine never seen');
    reviver.running(true);
    reviver.running(false);
    clock.pass(999);
    equal(manager.activations, [], 'within 1 s');
    clock.pass(1);
    equal(manager.activations, [['punto-ru', false]], 'after 1 s');
    clock.pass(120000);
    equal(manager.activations.length, 1, 'an engine that does not come back');
});

test('Short absence and other sources are left alone', () => {
    const manager = new Manager('punto-ru', 'us', 'punto-us', 'punto-ru');
    const {clock, reviver} = revived(manager);
    reviver.running(true);
    reviver.running(false);
    clock.pass(900);
    reviver.running(true);
    clock.pass(60000);
    equal(manager.activations, [], 'short absence');

    for (const current of [manager.inputSources[0], null]) {
        manager.currentSource = current;
        reviver.running(false);
        clock.pass(60000);
        reviver.running(true);
        equal(manager.activations, [], `source ${current?.id}`);
    }

    // A wait that activated nothing does not delay the next one.
    reviver.running(false);
    clock.pass(1000);
    reviver.running(true);
    manager.currentSource = manager.inputSources[2];
    reviver.running(false);
    clock.pass(1000);
    equal(manager.activations.length, 1, 'after a wait without activation');

    reviver.running(true);
    clock.pass(60000);
    reviver.running(false);
    reviver.destroy();
    clock.pass(60000);
    equal(manager.activations.length, 1, 'destroyed while waiting');
});

test('Engine that keeps dying is not started in a loop', () => {
    const manager = new Manager('punto-us', 'punto-us', 'punto-ru');
    const {clock, reviver} = revived(manager);
    reviver.running(true);
    reviver.running(false);
    clock.pass(1000);
    equal(manager.activations.length, 1, 'first');
    reviver.running(true);
    clock.pass(5000);
    reviver.running(false);
    clock.pass(24999);
    equal(manager.activations.length, 1, 'before 30 s');
    clock.pass(1);
    equal(manager.activations.length, 2, 'after 30 s');
});
