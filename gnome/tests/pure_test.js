import {programName} from '../extension/program.js';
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
