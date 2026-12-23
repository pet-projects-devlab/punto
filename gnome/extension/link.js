import Gio from 'gi://Gio';
import GLib from 'gi://GLib';

const NAME = 'org.punto.IBus';
const PATH = '/org/punto/IBus';
const INTERFACE = 'org.punto.IBus1';
const NOT_ATTACHED = 'org.punto.IBus1.Error.NotAttached';

// The connection to the engine program, whenever it is on the session bus. Never starts it.
export class EngineLink {
    // onRunning(boolean) at the start and on each change. On signals of the engine: onSwitch(engineName),
    // onRead(request) when it wants the primary selection, see answer(), and onRefused(reason).
    constructor({onSwitch, onRunning, onRead, onRefused}) {
        this._onRunning = onRunning;
        this._signals = {
            SwitchEngine: onSwitch,
            ReadPrimarySelection: request => {
                this._engine.asked.add(request);
                onRead?.(request);
            },
            Refused: reason => onRefused?.(reason),
        };
        this._program = '';
        // {connection, name, subscription, attached, program, asked, logged} of the program that has the bus name
        this._engine = null;
        this._watch = Gio.bus_watch_name(Gio.BusType.SESSION, NAME, Gio.BusNameWatcherFlags.NONE,
            (connection, _name, owner) => this._appeared(connection, owner), () => this._vanished());
    }

    setProgram(name) {
        this._program = name;
        this._sendProgram();
    }

    // The answer to a request for the primary selection: `changed` in microseconds of the monotonic clock. Goes
    // only to the engine that asked, and once.
    async answer(request, changed, tooLong, text) {
        const engine = this._engine;
        if (!engine?.asked.delete(request))
            return;
        try {
            await this._call(engine, 'SetPrimarySelection',
                new GLib.Variant('(uxbs)', [request, changed, tooLong, text]));
        } catch (error) {
            this._failed(engine, error);
        }
    }

    destroy() {
        if (!this._watch)
            return;
        Gio.bus_unwatch_name(this._watch);
        this._watch = 0;
        const engine = this._engine;
        this._forget();
        // Also when Attach is not answered yet: the bus keeps the order of the calls.
        if (engine)
            this._call(engine, 'Detach').catch(() => {});
    }

    _appeared(connection, name) {
        this._forget();
        const engine = {connection, name, attached: false, program: '', asked: new Set(), logged: false};
        engine.subscription = connection.signal_subscribe(name, INTERFACE, null, PATH, null,
            Gio.DBusSignalFlags.NONE, (_connection, _sender, _path, _interface, signal, args) => {
                // A signal may still be on its way after the end.
                if (engine === this._engine)
                    this._signals[signal]?.(args.deepUnpack()[0]);
            });
        this._engine = engine;
        this._onRunning(true);
        this._attach(engine);
    }

    _vanished() {
        this._forget();
        this._onRunning(false);
    }

    _forget() {
        this._engine?.connection.signal_unsubscribe(this._engine.subscription);
        this._engine = null;
    }

    async _attach(engine) {
        try {
            await this._call(engine, 'Attach');
            engine.attached = true;
            this._sendProgram();
        } catch (error) {
            this._failed(engine, error);
        }
    }

    async _sendProgram() {
        const engine = this._engine;
        if (!engine?.attached || engine.program === this._program)
            return;
        engine.program = this._program;
        try {
            await this._call(engine, 'SetProgram', new GLib.Variant('(s)', [this._program]));
        } catch (error) {
            this._failed(engine, error);
        }
    }

    _failed(engine, error) {
        if (engine !== this._engine)
            return;
        // Another program took over: two of them must not fight for the engine.
        if (error instanceof GLib.Error && Gio.DBusError.get_remote_error(error) === NOT_ATTACHED) {
            engine.attached = false;
        } else if (!engine.logged) {
            engine.logged = true;
            console.warn(`Punto: the engine cannot be reached: ${error.message}`);
        }
    }

    _call({connection, name}, method, args = null) {
        return new Promise((resolve, reject) => {
            connection.call(name, PATH, INTERFACE, method, args, null, Gio.DBusCallFlags.NO_AUTO_START, -1, null,
                (_connection, result) => {
                    try {
                        resolve(connection.call_finish(result));
                    } catch (error) {
                        reject(error);
                    }
                });
        });
    }
}
