// evdev codes, left and right
const MODIFIERS = {shift: [42, 54], ctrl: [29, 97], alt: [56, 100], super: [125, 126]};
const SHIFT_STATE = 1;
const LOOK = 50;
const LIMIT = 1000;
const RECOGNISED = 5000;

// Delivers the keys and texts of the engine to the focused application, in their order: Mutter of GNOME 50 loses the
// keys an input method forwards. Types whole taps on a virtual keyboard, because Mutter counts the presses of a
// key over all keyboards: a second press of a key that is held down is lost. Codes are evdev codes. Logs nothing.
export class Forwarder {
    // send(code, press) types on the virtual keyboard, commit(text) enters a text, modifiers() -> {shift, ctrl, alt,
    // super} tells what is held down now. `clock`: {now() -> ms, after(ms, done) -> function that cancels}.
    constructor({send, commit, modifiers, clock}) {
        this._send = send;
        this._commit = commit;
        this._modifiers = modifiers;
        this._clock = clock;
        this._waiting = [];         // {code, shift} or {text}
        this._since = null;         // when the first of them began to wait for something with a limit
        this._expected = [];        // {code, press, until, awaited}: events of the taps that have not come yet
        this._held = new Set();     // codes of the keys down on the keyboards of the user
        this._cancel = null;
    }

    // A key of the engine; `state` as IBus tells it. A release is part of the tap already.
    forward(code, state, press) {
        if (!press || MODIFIERS.shift.includes(code))
            return;
        this._waiting.push({code, shift: (state & SHIFT_STATE) !== 0});
        this._go();
    }

    commit(text) {
        this._waiting.push({text});
        this._go();
    }

    // To be asked about every key event of the Shell. `own`: it comes from a virtual keyboard. True when it belongs to
    // a tap and must go to the application, not to the engine.
    filter(code, press, own) {
        if (own) {
            this._forgetOld();
            // The next one, unless the Shell lost those before it.
            const index = this._expected.findIndex(event => event.code === code && event.press === press);
            if (index >= 0) {
                this._expected.splice(0, index + 1);
                this._goSoon();
                return true;
            }
        }
        // The keyboard on the screen is a virtual one, too.
        if (press) {
            this._held.add(code);
        } else {
            this._held.delete(code);
            this._goSoon();
        }
        return false;
    }

    // Another window has the focus: what waits is not for it. The events on their way are still recognised.
    drop() {
        this._stop();
        this._waiting = [];
        this._since = null;
        this._expected.forEach(event => {
            event.awaited = false;
        });
    }

    destroy() {
        this.drop();
        this._expected = [];
        this._held.clear();
    }

    _stop() {
        this._cancel?.();
        this._cancel = null;
    }

    _goAfter(ms) {
        this._stop();
        this._cancel = this._clock.after(ms, () => {
            this._cancel = null;
            this._go();
        });
    }

    // In a new turn of the main loop: the event goes to the application only after the filter returned.
    _goSoon() {
        if (this._waiting.length)
            this._goAfter(0);
    }

    _go() {
        this._stop();
        while (this._waiting.length) {
            const wait = this._wait(this._waiting[0]);
            if (wait > 0) {
                this._goAfter(wait);
                return;
            }
            this._since = null;
            const {text, code, shift} = this._waiting.shift();
            if (text === undefined)
                this._tap(code, shift);
            else
                this._commit(text);
        }
    }

    // Milliseconds until the next look at the first output, 0 when it can go now.
    _wait({text, code}) {
        if (text !== undefined) {
            if (!this._expected.some(event => event.awaited))
                return 0;
            const left = this._left();
            if (left === 0) {
                this._expected.forEach(event => {
                    event.awaited = false;
                });
            }
            return left;
        }
        // Ctrl+BackSpace would delete a word. Control itself is tapped because Alt is held.
        if (!MODIFIERS.ctrl.includes(code) && ['ctrl', 'alt', 'super'].some(name => this._isDown(name))) {
            this._since = null;
            return LOOK;
        }
        if (!this._held.has(code))
            return 0;
        const left = this._left();
        if (left === 0)
            this._held.delete(code);  // perhaps the Shell kept its release for itself
        return Math.min(LOOK, left);
    }

    // The rest of the time the first output may wait.
    _left() {
        this._since ??= this._clock.now();
        return Math.max(0, this._since + LIMIT - this._clock.now());
    }

    // Whether the user holds the modifier down. The Shell also tells one that a tap has pressed.
    _isDown(name) {
        this._forgetOld();
        if (this._expected.some(({code}) => MODIFIERS[name].includes(code)))
            return MODIFIERS[name].some(code => this._held.has(code));
        return Boolean(this._modifiers()[name]);
    }

    _tap(code, shift) {
        const events = [[code, true], [code, false]];
        if (shift && !this._isDown('shift')) {
            events.unshift([MODIFIERS.shift[0], true]);
            events.push([MODIFIERS.shift[0], false]);
        }
        const until = this._clock.now() + RECOGNISED;
        for (const [each, press] of events) {
            this._expected.push({code: each, press, until, awaited: true});
            this._send(each, press);
        }
    }

    _forgetOld() {
        this._expected = this._expected.filter(event => event.until >= this._clock.now());
    }
}

// Puts the forwarder in the place of the two functions of the Shell's input method, for as long as `mayWork()` holds.
// Returns the function that gives them back and ends the forwarder.
export function attach(inputMethod, forwarder, mayWork) {
    const {forward_key: forwardKey, commit} = inputMethod;
    // On the object, before the functions of its class. The Shell adds the 8 of X11 to the code.
    inputMethod.forward_key = (keyval, code, state, time, press) => {
        if (mayWork())
            forwarder.forward(code - 8, state, press);
        else
            forwardKey.call(inputMethod, keyval, code, state, time, press);
    };
    inputMethod.commit = text => {
        if (mayWork())
            forwarder.commit(text);
        else
            commit.call(inputMethod, text);
    };
    return () => {
        delete inputMethod.forward_key;
        delete inputMethod.commit;
        forwarder.destroy();
    };
}
