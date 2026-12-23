// The link with the engine program and a private ibus-daemon.
import IBus from 'gi://IBus';

import {EngineLink} from '../extension/link.js';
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

    press(keyval, code) {
        if (!this._context.process_key_event(keyval, code, 0))
            this._handle(keyval);
        this._context.process_key_event(keyval, code, IBus.ModifierType.RELEASE_MASK);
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
    const link = new EngineLink({
        onSwitch: engine => requests.push(engine),
        onRunning: isRunning => {
            running = isRunning;
        },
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
    link.destroy();
});
