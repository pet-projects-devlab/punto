// The link with the engine program and a private ibus-daemon.
import GLib from 'gi://GLib';
import IBus from 'gi://IBus';

import {ACTIONS, recorded} from '../extension/hotkeys.js';
import {EngineLink} from '../extension/link.js';
import {PrimaryReader} from '../extension/primary.js';
import {equal, sleep, test, until} from './harness.js';

const PAUSE = 119;  // evdev code

// An application with one text field; its input context has the client name of the Shell.
class Field {
    constructor(bus) {
        this.text = '';
        this._context = bus.create_input_context('gnome-shell');
        this._context.set_capabilities(IBus.Capabilite.FOCUS | IBus.Capabilite.SURROUNDING_TEXT);
        this._context.connect('commit-text', (_context, text) => this._insert(text.get_text()));
        this._context.connect('forward-key-event', (_context, keyval, _code, state) => {
            if (!(state & IBus.ModifierType.RELEASE_MASK))
                this._handle(keyval);
        });
        this._context.focus_in();
        this._report();
    }

    press(keyval, code, state = 0) {
        if (!this._context.process_key_event(keyval, code, state))
            this._handle(keyval);
        this._context.process_key_event(keyval, code, state | IBus.ModifierType.RELEASE_MASK);
    }

    type(word) {
        for (const letter of word)
            this.press(letter.charCodeAt(0), 16 + letter.charCodeAt(0) % 32);
    }

    _handle(keyval) {
        this._insert(keyval === IBus.KEY_BackSpace ? '\x7f' : String.fromCharCode(keyval));
    }

    _insert(text) {
        for (const letter of text)
            this.text = letter === '\x7f' ? this.text.slice(0, -1) : this.text + letter;
        this._report();
    }

    _report() {
        this._context.set_surrounding_text(IBus.Text.new_from_string(this.text), this.text.length, this.text.length);
    }
}

test('Real engine and extension work together', async () => {
    IBus.init();
    const bus = IBus.Bus.new();
    equal(bus.is_connected(), true, 'connected to ibus-daemon');
    const requests = [];
    let running = false;
    let primary = '';
    const link = new EngineLink({
        onSwitch: engine => requests.push(engine),
        onRunning: isRunning => {
            running = isRunning;
        },
        onRead: request => reader.asked(request),
    });
    const reader = new PrimaryReader({
        read: done => done(primary),
        mayRead: () => true,
        answer: (...facts) => link.answer(...facts),
    });
    link.setProgram('org.gnome.TextEditor');
    const field = new Field(bus);
    equal(bus.set_global_engine('punto-us'), true, 'punto-us active');
    equal(await until(() => running), true, 'the engine runs');
    await sleep(100);

    field.type('ghbdtn');
    field.press(IBus.KEY_Pause, PAUSE);
    await until(() => requests.length === 1);
    // The Shell activates the engine asked for; the word survives that.
    equal(bus.set_global_engine(requests[0]), true, 'requested engine active');
    equal(await until(() => field.text === 'привет', 1000), true, `word converted (${field.text})`);
    field.press(IBus.KEY_Pause, PAUSE);
    await until(() => requests.length === 2, 1000);
    equal(requests, ['punto-ru', 'punto-us'], 'requests');
    equal(await until(() => field.text === 'ghbdtn', 1000), true, `word restored (${field.text})`);
    equal(bus.set_global_engine(requests[1]), true, 'requested engine active');

    // The field does not report its selection, so the text goes to the end, as it is replaced by the application.
    field.type(' ');
    primary = 'vbh';
    reader.changed(GLib.get_monotonic_time());
    field.press(IBus.KEY_Pause, PAUSE, IBus.ModifierType.SHIFT_MASK);
    equal(await until(() => field.text === 'ghbdtn мир', 1000), true, `selection converted (${field.text})`);
    equal(await until(() => requests.length === 3, 1000), true, 'switch after the selection');
    reader.destroy();
    link.destroy();
});

test('IBus reads every stored name', () => {
    const lists = Object.fromEntries(ACTIONS.map(action => [action, []]));
    const names = key => recorded('convert-selection', key, {ctrl: true}, lists).entries
        .map(entry => entry.replace(/<.*>/, ''));
    const letters = 'abcdefghijklmnopqrstuvwxyz'.split('');
    const functionKeys = Array.from({length: 35}, (_, index) => `F${index + 1}`);
    for (const key of ['Pause', 'Break', 'Scroll_Lock', 'Insert', ...functionKeys, ...letters]) {
        const stored = names(key);
        equal(stored.length > 0, true, `${key} is stored`);
        for (const name of stored)
            equal([0, IBus.KEY_VoidSymbol].includes(IBus.keyval_from_name(name)), false, `${name} is unknown`);
    }
    const typed = index => letters.map(key => IBus.keyval_to_unicode(IBus.keyval_from_name(names(key)[index]))).join('');
    equal(typed(0), letters.join(''), 'Latin letters');
    equal(typed(1), 'фисвуапршолдьтщзйкыегмцчня', 'small Russian letters');
    equal(typed(2), 'ФИСВУАПРШОЛДЬТЩЗЙКЫЕГМЦЧНЯ', 'capital Russian letters');
});
