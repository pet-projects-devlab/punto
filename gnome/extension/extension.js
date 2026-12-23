import GLib from 'gi://GLib';
import Shell from 'gi://Shell';

import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import {getInputSourceManager} from 'resource:///org/gnome/shell/ui/status/keyboard.js';

import {Indicator} from './indicator.js';
import {EngineLink} from './link.js';
import {programName} from './program.js';
import {Reviver} from './reviver.js';
import {missing, reactivate, switchTo} from './sources.js';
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

export default class PuntoExtension extends Extension {
    enable() {
        this._running = false;
        this._sources = getInputSourceManager();
        this._settings = this._findSettings();
        this._indicator = new Indicator(this.dir.resolve_relative_path('icons/punto-symbolic.svg'),
            texts(GLib.get_language_names()), on => this._settings?.set_boolean('enabled', on));
        Main.panel.addToStatusArea(this.uuid, this._indicator);
        this._reviver = new Reviver(() => reactivate(this._sources), CLOCK);
        this._link = new EngineLink({
            onSwitch: engine => switchTo(this._sources, engine),
            onRunning: running => {
                this._running = running;
                this._reviver.running(running);
                this._refresh();
            },
        });

        this._settings?.connectObject('changed::enabled', () => this._refresh(), this);
        this._sources.connectObject('sources-changed', () => this._refresh(), this);
        global.display.connectObject('notify::focus-window', () => this._sendProgram(), this);
        Shell.WindowTracker.get_default().connectObject('notify::focus-app', () => this._sendProgram(), this);
        this._refresh();
        this._sendProgram();
    }

    // Also called for the lock screen: there the extension must not work.
    disable() {
        Shell.WindowTracker.get_default().disconnectObject(this);
        global.display.disconnectObject(this);
        this._sources.disconnectObject(this);
        this._settings?.disconnectObject(this);
        this._link.destroy();
        this._reviver.destroy();
        this._indicator.destroy();
        this._link = this._reviver = this._indicator = this._settings = this._sources = null;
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
        }));
    }

    _sendProgram() {
        const window = global.display.focus_window;
        const app = window ? Shell.WindowTracker.get_default().get_window_app(window) : null;
        this._link.setProgram(programName({
            desktopId: app && !app.is_window_backed() ? app.get_id() : null,
            snapInstance: app?.get_app_info()?.get_string('X-SnapInstanceName'),
            gtkAppId: window?.get_gtk_application_id(),
            wmClass: window?.get_wm_class(),
        }));
    }
}
