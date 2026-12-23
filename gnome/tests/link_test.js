import Gio from 'gi://Gio';
import GLib from 'gi://GLib';

import {EngineLink} from '../extension/link.js';
import {equal, sleep, test, until} from './harness.js';

const NAME = 'org.punto.IBus';
const PATH = '/org/punto/IBus';
const INTERFACE = 'org.punto.IBus1';
const NOT_ATTACHED = 'org.punto.IBus1.Error.NotAttached';
const DESCRIPTION = `<node><interface name="${INTERFACE}">
  <method name="Attach"/>
  <method name="Detach"/>
  <method name="SetProgram"><arg type="s" direction="in"/></method>
  <method name="SetPrimarySelection"><arg type="s" direction="in"/></method>
</interface></node>`;

// A program with its own connection to the bus. As the engine it notes the calls it gets as text.
class Service {
    constructor() {
        this.calls = [];
        this.refuse = null;     // method answered with NotAttached
        this.silent = false;    // calls are noted, but not answered
        this._connection = Gio.DBusConnection.new_for_address_sync(GLib.getenv('DBUS_SESSION_BUS_ADDRESS'),
            Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, null, null);
        this._connection.register_object(PATH, Gio.DBusNodeInfo.new_for_xml(DESCRIPTION).interfaces[0],
            (_connection, sender, _path, _interface, method, args, invocation) => {
                this.caller = sender;
                this.calls.push([method, ...args.deepUnpack()].join(' '));
                if (method === this.refuse)
                    invocation.return_dbus_error(NOT_ATTACHED, 'Another caller is attached');
                else if (!this.silent)
                    invocation.return_value(null);
            }, null, null);
    }

    _bus(method, args) {
        this._connection.call_sync('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus', method,
            args, null, Gio.DBusCallFlags.NONE, -1, null);
    }

    start() {
        this._bus('RequestName', new GLib.Variant('(su)', [NAME, 4]));
        return this;
    }

    stop() {
        this._bus('ReleaseName', new GLib.Variant('(s)', [NAME]));
    }

    ask(engine, receiver = this.caller) {
        this._connection.emit_signal(receiver, PATH, INTERFACE, 'SwitchEngine', new GLib.Variant('(s)', [engine]));
    }

    close() {
        this._connection.close_sync(null);
    }

    async got(...calls) {
        await until(() => this.calls.length >= calls.length, 1000);
        await sleep(50);
        equal(this.calls, calls, 'calls');
    }
}

// Runs `body` with a link and services that are gone afterwards.
async function linked(body) {
    const services = [];
    const seen = {switches: [], running: []};
    const link = new EngineLink({
        onSwitch: engine => seen.switches.push(engine),
        onRunning: running => seen.running.push(running),
    });
    try {
        await body(link, seen, () => {
            services.push(new Service());
            return services.at(-1);
        });
    } finally {
        link.destroy();
        services.forEach(service => service.close());
        await sleep(50);
    }
}

test('Engine that starts later is attached', () => linked(async (link, seen, service) => {
    await until(() => seen.running.length > 0, 1000);
    equal(seen.running, [false], 'running at the start');
    link.setProgram('firefox');
    const engine = service().start();
    await engine.got('Attach', 'SetProgram firefox');
    equal(seen.running, [false, true], 'running');
}));

test('Restarted engine is attached again', () => linked(async (link, seen, service) => {
    const first = service().start();
    link.setProgram('firefox');
    await first.got('Attach', 'SetProgram firefox');
    first.stop();
    await until(() => seen.running.at(-1) === false);
    link.setProgram('gimp');
    const second = service().start();
    await second.got('Attach', 'SetProgram gimp');
    second.ask('punto-ru');
    await until(() => seen.switches.length > 0, 1000);
    equal(seen.switches, ['punto-ru'], 'switches');
    first.ask('punto-us', second.caller);
    await first.got('Attach', 'SetProgram firefox');
    equal(seen.switches, ['punto-ru'], 'switches after a request of the old engine');

    // An engine that leaves while it is being attached.
    second.stop();
    const third = service();
    third.silent = true;
    third.start();
    await third.got('Attach');
    third.stop();
    await until(() => seen.running.at(-1) === false);
    const fourth = service().start();
    await fourth.got('Attach', 'SetProgram gimp');
}));

test('Foreign request is ignored', () => linked(async (_link, seen, service) => {
    const engine = service().start();
    await engine.got('Attach');
    service().ask('punto-ru', engine.caller);
    service().ask('punto-ru', null);
    await sleep(100);
    equal(seen.switches, [], 'switches');
}));

test('Another attached caller is left alone', () => linked(async (link, _seen, service) => {
    const engine = service().start();
    await engine.got('Attach');
    engine.refuse = 'SetProgram';
    link.setProgram('firefox');
    await engine.got('Attach', 'SetProgram firefox');
    link.setProgram('gimp');
    await engine.got('Attach', 'SetProgram firefox');
    engine.stop();
    const next = service().start();
    await next.got('Attach', 'SetProgram gimp');
}));

test('Unchanged program is not sent again', () => linked(async (link, _seen, service) => {
    const engine = service().start();
    await engine.got('Attach');
    link.setProgram('firefox');
    link.setProgram('firefox');
    await engine.got('Attach', 'SetProgram firefox');
    link.setProgram('firefox');
    await engine.got('Attach', 'SetProgram firefox');
    link.setProgram('');
    await engine.got('Attach', 'SetProgram firefox', 'SetProgram ');
}));

test('Engine gets only the program', () => linked(async (link, _seen, service) => {
    link.setProgram('firefox');
    const engine = service().start();
    await engine.got('Attach', 'SetProgram firefox');
    link.setProgram('gimp');
    link.setProgram('org.gnome.TextEditor');
    link.destroy();
    await engine.got('Attach', 'SetProgram firefox', 'SetProgram gimp', 'SetProgram org.gnome.TextEditor', 'Detach');
}));

test('Disabled link ends', () => linked(async (link, seen, service) => {
    const engine = service().start();
    await engine.got('Attach');
    const running = seen.running.length;
    link.destroy();
    link.destroy();
    link.setProgram('firefox');
    await engine.got('Attach', 'Detach');
    engine.ask('punto-ru');
    engine.stop();
    const next = service().start();
    await next.got();
    equal(seen.switches, [], 'switches');
    equal(seen.running.length, running, 'reports after the end');

    // Ended before the bus answered at all.
    const early = new EngineLink({onSwitch: () => seen.switches.push('early'), onRunning: () => seen.running.push('early')});
    early.destroy();
    await next.got();
    equal(seen.running.length, running, 'reports of a link ended at once');

    // Ended while Attach is not answered.
    next.silent = true;
    const waiting = new EngineLink({onSwitch: () => {}, onRunning: () => {}});
    waiting.setProgram('firefox');
    await next.got('Attach');
    waiting.destroy();
    await next.got('Attach', 'Detach');
}));
