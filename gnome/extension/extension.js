import Clutter from 'gi://Clutter';
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import Meta from 'gi://Meta';
import Shell from 'gi://Shell';
import St from 'gi://St';

import {Extension, InjectionManager} from 'resource:///org/gnome/shell/extensions/extension.js';
import {InputMethod} from 'resource:///org/gnome/shell/misc/inputMethod.js';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import {getInputSourceManager} from 'resource:///org/gnome/shell/ui/status/keyboard.js';

import {attach, Forwarder} from './forwarder.js';
import {Indicator} from './indicator.js';
import {EngineLink} from './link.js';
import {PrimaryReader} from './primary.js';
import {programName} from './program.js';
import {withProgram} from './programs.js';
import {Reviver} from './reviver.js';
import {active, missing, reactivate, switchTo} from './sources.js';
import {texts} from './texts.js';
import {view} from './view.js';

const CLOCK = {
    now: () => GLib.get_monotonic_time() / 1000,
    after: (ms, done) => {
        const source = GLib.timeout_add(GLib.PRIORITY_DEFAULT, ms, () => {
            done();
            return GLib.SOURCE_REMOVE;
        });
        return () => GLib.source_remove(source);
    },
};

// The name Mutter gives to the devices of create_virtual_device().
const VIRTUAL_KEYBOARD = 'Virtual keyboard device for seat';

export default class PuntoExtension extends Extension {
    enable() {
        this._running = false;
        this._sources = getInputSourceManager();
        this._settings = this._findSettings();
        this._icon = Gio.FileIcon.new(this.dir.resolve_relative_path('icons/punto-symbolic.svg'));
        this._texts = texts(GLib.get_language_names());
        this._focus = {program: '', programLabel: '', desktop: false};
        this._indicator = new Indicator(this._icon, this._texts, {
            onToggled: on => this._settings?.set_boolean('enabled', on),
            onExcluded: on => this._exclude(on),
            onSettings: () => this._showPreferences(),
        });
        Main.panel.addToStatusArea(this.uuid, this._indicator);
        this._reviver = new Reviver(() => reactivate(this._sources), CLOCK);
        this._reader = new PrimaryReader({
            read: done => St.Clipboard.get_default().get_text(St.ClipboardType.PRIMARY, (_clipboard, text) => done(text)),
            mayRead: () => active(this._sources),
            answer: (...facts) => this._link.answer(...facts),
        });
        this._link = new EngineLink({
            onSwitch: engine => switchTo(this._sources, engine),
            onRunning: running => {
                this._running = running;
                this._reviver.running(running);
                this._refresh();
            },
            onRead: request => this._reader.asked(request),
            onRefused: reason => this._showRefusal(reason),
        });

        this._deliverKeys();
        this._settings?.connectObject('changed', () => this._refresh(), this);
        this._sources.connectObject('sources-changed', () => this._refresh(), this);
        // Only the time of the change; the text is read when the engine asks.
        global.display.get_selection().connectObject('owner-changed', (_selection, type) => {
            if (type === Meta.SelectionType.SELECTION_PRIMARY)
                this._reader.changed(GLib.get_monotonic_time());
        }, this);
        global.display.connectObject('notify::focus-window', () => this._focusChanged(), this);
        Shell.WindowTracker.get_default().connectObject('notify::focus-app', () => this._focusChanged(), this);
        this._focusChanged();
    }

    // Also called for the lock screen: there the extension must not work.
    disable() {
        Shell.WindowTracker.get_default().disconnectObject(this);
        global.display.disconnectObject(this);
        global.display.get_selection().disconnectObject(this);
        this._sources.disconnectObject(this);
        this._injections.clear();
        this._detach();
        this._settings?.disconnectObject(this);
        this._link.destroy();
        this._reader.destroy();
        this._reviver.destroy();
        this._indicator.destroy();
        this._link = this._reader = this._reviver = this._indicator = this._settings = this._sources = null;
        this._icon = this._texts = this._focus = null;
        this._injections = this._detach = this._forwarder = this._keyboard = this._focusWindow = null;
    }

    // Takes the keys and texts of the engine from the input method of the Shell; see forwarder.js.
    _deliverKeys() {
        const inputMethod = Main.inputMethod;
        const commit = inputMethod.commit;
        this._keyboard = Clutter.get_default_backend().get_default_seat()
            .create_virtual_device(Clutter.InputDeviceType.KEYBOARD_DEVICE);
        this._forwarder = new Forwarder({
            send: (code, press) => this._keyboard.notify_key(GLib.get_monotonic_time(), code,
                press ? Clutter.KeyState.PRESSED : Clutter.KeyState.RELEASED),
            commit: text => commit.call(inputMethod, text),
            modifiers: () => {
                const [, , state] = global.get_pointer();
                return {
                    shift: (state & Clutter.ModifierType.SHIFT_MASK) !== 0,
                    ctrl: (state & Clutter.ModifierType.CONTROL_MASK) !== 0,
                    alt: (state & Clutter.ModifierType.MOD1_MASK) !== 0,
                    super: (state & (Clutter.ModifierType.MOD4_MASK | Clutter.ModifierType.SUPER_MASK)) !== 0,
                };
            },
            clock: CLOCK,
        });
        this._detach = attach(inputMethod, this._forwarder, () => active(this._sources));
        const forwarder = this._forwarder;
        this._injections = new InjectionManager();
        this._injections.overrideMethod(InputMethod.prototype, 'vfunc_filter_key_event', original => function (event) {
            const own = event.get_source_device()?.get_device_name() === VIRTUAL_KEYBOARD;
            const press = event.type() === Clutter.EventType.KEY_PRESS;
            return forwarder.filter(event.get_key_code() - 8, press, own) ? false : original.call(this, event);
        });
    }

    // Null when the settings of the engine are not installed.
    _findSettings() {
        try {
            return this.getSettings('org.punto.ibus');
        } catch {
            return null;
        }
    }

    _refresh() {
        this._indicator.showState(view({
            settings: this._settings !== null,
            enabled: this._settings?.get_boolean('enabled') ?? true,
            running: this._running,
            sourcesMissing: missing(this._sources),
            excluded: this._settings?.get_strv('excluded-programs'),
            ...this._focus,
        }));
    }

    _exclude(on) {
        const list = this._settings.get_strv('excluded-programs');
        this._settings.set_strv('excluded-programs', withProgram(list, this._focus.program, on));
    }

    // GNOME refuses to open a second window and leaves the first one where it is.
    _showPreferences() {
        const open = global.get_window_actors().map(actor => actor.meta_window).find(window =>
            window.get_wm_class() === 'org.gnome.Shell.Extensions' && window.get_title() === this.metadata.name);
        if (open)
            Main.activateWindow(open);
        else
            this.openPreferences();
    }

    _showRefusal(reason) {
        const text = this._texts.refusals[reason];
        if (text)
            Main.osdWindowManager.showAll(this._icon, text, null, null);
    }

    _focusChanged() {
        const window = global.display.focus_window;
        if (window !== this._focusWindow) {
            this._focusWindow = window;
            this._forwarder.drop();
        }
        const app = window ? Shell.WindowTracker.get_default().get_window_app(window) : null;
        const program = programName({
            desktopId: app && !app.is_window_backed() ? app.get_id() : null,
            snapInstance: app?.get_app_info()?.get_string('X-SnapInstanceName'),
            gtkAppId: window?.get_gtk_application_id(),
            wmClass: window?.get_wm_class(),
        });
        this._focus = {
            program,
            programLabel: app && !app.is_window_backed() ? app.get_name() : '',
            desktop: window?.get_window_type() === Meta.WindowType.DESKTOP,
        };
        this._link.setProgram(program);
        this._refresh();
    }
}
