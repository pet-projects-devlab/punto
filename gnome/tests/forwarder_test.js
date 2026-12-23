import {attach, Forwarder} from '../extension/forwarder.js';
import {equal, test} from './harness.js';

// evdev codes and the state bit of Shift
const [BACKSPACE, TAB, ENTER, CTRL, SHIFT, X, K, Y] = [14, 15, 28, 29, 42, 45, 37, 21];
const SHIFTED = 1;

// A forwarder with a clock moved by hand, that notes its output as text.
class Fixture {
    constructor() {
        this.output = [];
        this.down = {};     // the modifiers the Shell tells
        this.time = 0;
        this.timers = [];
        this.looks = 0;     // timers that ended
        this.forwarder = new Forwarder({
            send: (code, press) => this.output.push(`${press ? '+' : '-'}${code}`),
            commit: text => this.output.push(text),
            modifiers: () => this.down,
            clock: {
                now: () => this.time,
                after: (ms, done) => {
                    const timer = {at: this.time + ms, done};
                    this.timers.push(timer);
                    return () => {
                        this.timers = this.timers.filter(each => each !== timer);
                    };
                },
            },
        });
    }

    // Lets `ms` pass; 0 is the next turn of the main loop.
    pass(ms = 0) {
        const end = this.time + ms;
        for (;;) {
            const next = this.timers.filter(timer => timer.at <= end).sort((a, b) => a.at - b.at)[0];
            if (!next)
                break;
            this.timers = this.timers.filter(timer => timer !== next);
            this.time = Math.max(this.time, next.at);
            this.looks++;
            next.done();
        }
        this.time = end;
    }

    // A forwarded key, press and release, as the engine sends it.
    key(code, state = 0) {
        this.forwarder.forward(code, state, true);
        this.forwarder.forward(code, state, false);
    }

    // An event of the user; the engine must get it.
    user(code, press, own = false) {
        equal(this.forwarder.filter(code, press, own), false, `event ${code} of the user goes to the engine`);
    }

    // An event of a tap; the application must get it.
    tapped(code, press) {
        equal(this.forwarder.filter(code, press, true), true, `event ${code} of a tap goes to the application`);
    }

    taps(code) {
        this.tapped(code, true);
        this.tapped(code, false);
    }

    // Checks the output since the last call.
    sent(...expected) {
        equal(this.output, expected, 'output');
        this.output = [];
    }
}

const tap = code => [`+${code}`, `-${code}`];

test('Forwarded press becomes a whole tap', () => {
    const f = new Fixture();
    f.key(BACKSPACE);
    f.key(K, SHIFTED);
    f.key(CTRL);
    f.sent(...tap(BACKSPACE), `+${SHIFT}`, ...tap(K), `-${SHIFT}`, ...tap(CTRL));
    f.taps(BACKSPACE);
    f.tapped(SHIFT, true);
    f.taps(K);
    f.tapped(SHIFT, false);
    f.taps(CTRL);

    f.key(SHIFT);
    f.sent();
    f.down = {shift: true};
    f.key(K, SHIFTED);
    f.sent(...tap(K));
    // A letter without Shift is sent although Shift is held.
    f.key(K);
    f.sent(...tap(K));

    // The Shell still tells the Shift of the tap before.
    const g = new Fixture();
    g.key(K, SHIFTED);
    g.down = {shift: true};
    g.output = [];
    g.key(Y, SHIFTED);
    g.sent(`+${SHIFT}`, ...tap(Y), `-${SHIFT}`);
});

test('Own taps do not reach the engine', () => {
    const f = new Fixture();
    f.user(BACKSPACE, true);
    f.user(BACKSPACE, false);
    f.key(BACKSPACE);
    f.key(X);
    // The user presses the same key while the events of the tap are on their way.
    f.user(BACKSPACE, true);
    f.taps(BACKSPACE);
    f.user(BACKSPACE, false);
    // The keyboard on the screen has a device of the same kind.
    f.user(Y, true, true);
    f.user(Y, false, true);
    f.taps(X);
    f.user(X, true, true);
    f.user(X, false, true);

    // Late events: the text has stopped waiting, or the output was dropped.
    f.key(ENTER);
    f.forwarder.commit('a');
    f.pass(1000);
    f.output = [];
    f.taps(ENTER);
    f.key(ENTER);
    f.forwarder.drop();
    f.taps(ENTER);
    f.key(ENTER);
    f.pass(5001);
    f.user(ENTER, true, true);
    f.user(ENTER, false, true);

    // The Shell lost an event: those after it are still known.
    f.key(X);
    f.key(ENTER);
    f.tapped(X, false);
    f.taps(ENTER);
});

test('Text waits for the taps before it', () => {
    const f = new Fixture();
    f.forwarder.commit('a');
    f.key(ENTER);
    f.forwarder.commit('b');
    f.sent('a', ...tap(ENTER));
    f.tapped(ENTER, true);
    f.pass();
    f.sent();
    f.tapped(ENTER, false);
    // The application gets the event after the filter has returned.
    f.sent();
    f.pass();
    f.sent('b');

    f.key(ENTER);
    f.forwarder.commit('c');
    f.key(TAB);
    f.pass(999);
    f.sent(...tap(ENTER));
    f.pass(1);
    f.sent('c', ...tap(TAB));
    f.pass(10000);
    f.sent();
    equal(f.timers, [], 'timers');
});

test('Key held down waits for its release', () => {
    const f = new Fixture();
    f.user(X, true);
    f.key(X);
    f.key(Y);
    f.pass(500);
    f.sent();
    f.user(X, false);
    f.sent();
    f.pass();
    f.sent(...tap(X), ...tap(Y));
    f.taps(X);
    f.taps(Y);

    f.user(X, true);
    f.key(X);
    f.key(Y);
    f.pass(999);
    f.sent();
    f.pass(1);
    f.sent(...tap(X), ...tap(Y));
    // The release was never seen: it costs one wait only.
    f.key(X);
    f.sent(...tap(X));
});

test('Taps wait for held modifiers', () => {
    const f = new Fixture();
    f.down = {ctrl: true};
    f.key(BACKSPACE);
    f.forwarder.commit('a');
    f.pass(2000);
    f.sent();
    f.down = {};
    f.pass(50);
    f.sent(...tap(BACKSPACE));
    f.taps(BACKSPACE);
    f.pass();
    f.sent('a');

    f.down = {alt: true};
    f.key(CTRL);
    f.sent(...tap(CTRL));
    // The Control the Shell tells is that of the tap.
    f.down = {ctrl: true};
    f.key(BACKSPACE);
    f.sent(...tap(BACKSPACE));
    f.taps(CTRL);
    f.taps(BACKSPACE);

    f.down = {super: true};
    f.key(X);
    f.sent();
    f.down = {};
    f.user(125, false);  // sooner than the next look
    f.pass();
    f.sent(...tap(X));
});

test('Waiting output does not reach another window', () => {
    const f = new Fixture();
    f.key(ENTER);
    f.forwarder.commit('a');
    f.output = [];
    f.forwarder.drop();
    f.taps(ENTER);
    f.pass(2000);
    f.sent();
    f.key(ENTER);
    f.forwarder.commit('b');
    f.sent(...tap(ENTER));
    f.taps(ENTER);
    f.pass();
    f.sent('b');
});

// The input method of the Shell, which notes what it is left to do.
class InputMethod {
    constructor() {
        this.calls = [];
    }

    forward_key(...args) {
        this.calls.push(['key', ...args]);
    }

    commit(text) {
        this.calls.push(['commit', text]);
    }
}

test('Other sources are left to GNOME', () => {
    const f = new Fixture();
    const shell = new InputMethod();
    let punto = true;
    attach(shell, f.forwarder, () => punto);
    shell.forward_key(0xFF0D, ENTER + 8, 0, 7, true);
    shell.forward_key(0xFF0D, ENTER + 8, 0, 7, false);
    shell.commit('a');
    f.sent(...tap(ENTER));
    punto = false;
    shell.forward_key(0xFF08, BACKSPACE + 8, SHIFTED, 8, true);
    shell.commit('b');
    equal(shell.calls, [['key', 0xFF08, BACKSPACE + 8, SHIFTED, 8, true], ['commit', 'b']], 'calls');
    f.sent();
    f.taps(ENTER);
    f.pass();
    f.sent('a');
});

test('Disabled extension leaves the Shell as it was', () => {
    for (const prepare of [f => f.key(ENTER), f => f.user(X, true)]) {
        const f = new Fixture();
        const shell = new InputMethod();
        const detach = attach(shell, f.forwarder, () => true);
        prepare(f);
        f.key(X);
        shell.commit('a');
        f.output = [];
        detach();
        equal(f.timers, [], 'timers');
        f.pass(5000);
        f.sent();
        equal(Object.keys(shell), ['calls'], 'own members');
        shell.forward_key(0xFF0D, ENTER + 8, 0, 7, true);
        shell.commit('b');
        equal(shell.calls, [['key', 0xFF0D, ENTER + 8, 0, 7, true], ['commit', 'b']], 'calls');
    }
});
