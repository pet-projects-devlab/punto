// The preferences window. GNOME runs this file in a process of its own, not in the Shell. Only GTK code is here; the
// rules are in hotkeys.js and applications.js.
import Adw from 'gi://Adw';
import Gdk from 'gi://Gdk';
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import Gtk from 'gi://Gtk';

import {ExtensionPreferences} from 'resource:///org/gnome/Shell/Extensions/js/extensions/prefs.js';

import {choices, excludedRows, withoutRow} from './applications.js';
import {ACTIONS, recorded, resetState, shown, without} from './hotkeys.js';
import {withProgram} from './programs.js';
import {texts} from './texts.js';

const EXCLUDED = 'excluded-programs';

// GDK and IBus know the same names.
function isKey(name) {
    return ![0, Gdk.KEY_VoidSymbol].includes(Gdk.keyval_from_name(name));
}

function installedApplications() {
    return Gio.AppInfo.get_all().map(app => ({
        id: app.get_id(),
        snapInstance: app.get_string('X-SnapInstanceName'),
        name: app.get_name(),
        visible: app.should_show(),
        icon: app.get_icon(),
    }));
}

function iconButton(iconName, label, onClicked) {
    const button = new Gtk.Button({
        icon_name: iconName,
        tooltip_text: label,
        valign: Gtk.Align.CENTER,
        css_classes: ['flat'],
    });
    button.update_property([Gtk.AccessibleProperty.LABEL], [label]);
    button.connect('clicked', onClicked);
    return button;
}

function buttonRow(label, onClicked) {
    const button = new Gtk.Button({label, css_classes: ['flat']});
    button.connect('clicked', onClicked);
    return new Adw.PreferencesRow({child: button, activatable: false, focusable: false});
}

// Names of programs and unreadable entries may look like markup.
function plainRow(title, properties = {}) {
    const row = new Adw.ActionRow({use_markup: false, ...properties});
    row.title = title;
    return row;
}

function programRow(name, application, properties) {
    const row = plainRow(application?.name ?? name, properties);
    const icon = application?.icon ?? Gio.ThemedIcon.new('application-x-executable');
    row.add_prefix(new Gtk.Image({gicon: icon, pixel_size: 32}));
    return row;
}

function dialogWith(title, content, properties) {
    const view = new Adw.ToolbarView({content});
    view.add_top_bar(new Adw.HeaderBar());
    return new Adw.Dialog({title, child: view, ...properties});
}

export default class PuntoPreferences extends ExtensionPreferences {
    fillPreferencesWindow(window) {
        const text = texts(GLib.get_language_names());
        const page = new Adw.PreferencesPage();
        window.add(page);
        const settings = this._findSettings();
        if (settings) {
            new Content(window, page, settings, text);
            return;
        }
        const group = new Adw.PreferencesGroup();
        group.add(new Adw.StatusPage({title: text.noSettings}));
        page.add(group);
    }

    // Null when the settings of the engine are not installed.
    _findSettings() {
        try {
            return this.getSettings('org.punto.ibus');
        } catch {
            return null;
        }
    }
}

// The three groups of the page. The handler of `close-request` keeps this object and the settings as long as the window.
class Content {
    constructor(window, page, settings, text) {
        this._window = window;
        this._settings = settings;
        this._texts = text;
        this._defaults = Object.fromEntries(
            ACTIONS.map(action => [action, settings.get_default_value(action).recursiveUnpack()]));

        const general = new Adw.PreferencesGroup();
        const enabled = new Adw.SwitchRow({title: text.enabled});
        settings.bind('enabled', enabled, 'active', Gio.SettingsBindFlags.DEFAULT);
        general.add(enabled);
        page.add(general);

        // By the key of the settings: what shows its present value.
        this._refresh = {};
        const hotkeys = new Adw.PreferencesGroup({title: text.hotkeys, description: text.hotkeysHint});
        for (const action of ACTIONS)
            hotkeys.add(this._actionRow(action));
        page.add(hotkeys);
        page.add(this._excludedGroup());

        for (const refresh of Object.values(this._refresh))
            refresh();
        const changed = settings.connect('changed', (_settings, key) => this._refresh[key]?.());
        // The process can outlive the window.
        window.connect('close-request', () => {
            settings.disconnect(changed);
            Gio.Settings.unbind(enabled, 'active');
            this._refresh = {};
            return false;
        });
    }

    _lists() {
        return Object.fromEntries(ACTIONS.map(action => [action, this._settings.get_strv(action)]));
    }

    _actionRow(action) {
        const text = this._texts;
        const row = new Adw.ExpanderRow({use_markup: false, title: text.actions[action]});
        const reset = iconButton('edit-undo-symbolic', text.reset, () => this._reset(action));
        row.add_suffix(reset);
        const add = buttonRow(text.addHotkey, () => this._record(action));
        let children = [];
        row.add_row(add);
        this._refresh[action] = () => {
            const lists = this._lists();
            const hotkeys = shown(lists[action], isKey);
            row.subtitle = hotkeys.join(', ') || text.off;
            reset.visible = resetState(action, lists, this._defaults).offered;
            // Only the rows inside change, so the action stays expanded.
            [...children, add].forEach(child => row.remove(child));
            children = hotkeys.map(hotkey => this._hotkeyRow(action, hotkey));
            [...children, add].forEach(child => row.add_row(child));
        };
        return row;
    }

    _hotkeyRow(action, hotkey) {
        const row = plainRow(hotkey);
        row.add_suffix(iconButton('user-trash-symbolic', this._texts.remove(hotkey), () =>
            this._settings.set_strv(action, without(this._settings.get_strv(action), hotkey, isKey))));
        return row;
    }

    _reset(action) {
        const {usedBy} = resetState(action, this._lists(), this._defaults);
        if (usedBy)
            this._window.add_toast(new Adw.Toast({title: this._refusal('used', usedBy)}));
        else
            this._settings.reset(action);
    }

    _refusal(reason, by) {
        const text = this._texts.keyRefusals[reason];
        return by ? text(this._texts.actions[by]) : text;
    }

    // Takes the next key that is not a modifier.
    _record(action) {
        const page = new Adw.StatusPage({title: this._texts.press, description: this._texts.pressHint});
        const dialog = dialogWith(this._texts.actions[action], page, {content_width: 420});
        // A closing dialog still gets the keys, for example from a held one.
        let closing = false;
        const close = () => {
            closing = true;
            dialog.close();
        };
        const keys = new Gtk.EventControllerKey({propagation_phase: Gtk.PropagationPhase.CAPTURE});
        keys.connect('key-pressed', (_keys, keyval, _code, state) => {
            if (closing)
                return true;
            const held = {
                ctrl: Boolean(state & Gdk.ModifierType.CONTROL_MASK),
                alt: Boolean(state & Gdk.ModifierType.ALT_MASK),
                shift: Boolean(state & Gdk.ModifierType.SHIFT_MASK),
                super: Boolean(state & Gdk.ModifierType.SUPER_MASK),
            };
            if (keyval === Gdk.KEY_Escape && !Object.values(held).includes(true)) {
                close();
                return true;
            }
            const result = recorded(action, Gdk.keyval_name(keyval), held, this._lists());
            if (result?.refused) {
                page.description = this._refusal(result.refused, result.by);
            } else if (result) {
                this._settings.set_strv(action, [...this._settings.get_strv(action), ...result.entries]);
                close();
            }
            return true;
        });
        dialog.add_controller(keys);
        dialog.present(this._window);
    }

    _excludedGroup() {
        const group = new Adw.PreferencesGroup({title: this._texts.excluded});
        const add = buttonRow(this._texts.addProgram, () => this._chooseProgram());
        let children = [];
        group.add(add);
        this._refresh[EXCLUDED] = () => {
            [...children, add].forEach(child => group.remove(child));
            children = excludedRows(this._settings.get_strv(EXCLUDED), installedApplications())
                .map(row => this._excludedRow(row));
            [...children, add].forEach(child => group.add(child));
        };
        return group;
    }

    _excludedRow(excluded) {
        const row = programRow(excluded.name, excluded.application);
        row.add_suffix(iconButton('user-trash-symbolic', this._texts.remove(row.title), () =>
            this._settings.set_strv(EXCLUDED, withoutRow(this._settings.get_strv(EXCLUDED), excluded))));
        return row;
    }

    _chooseProgram() {
        const applications = installedApplications();
        const search = new Gtk.SearchEntry({
            placeholder_text: this._texts.search,
            margin_start: 12,
            margin_end: 12,
            margin_bottom: 6,
        });
        const list = new Gtk.ListBox({
            selection_mode: Gtk.SelectionMode.NONE,
            valign: Gtk.Align.START,
            css_classes: ['boxed-list'],
            margin_start: 12,
            margin_end: 12,
            margin_top: 6,
            margin_bottom: 12,
        });
        const dialog = dialogWith(this._texts.addProgram, new Gtk.ScrolledWindow({child: list}),
            {content_width: 420, content_height: 520, focus_widget: search});
        dialog.child.add_top_bar(search);

        let offered = [];
        const fill = () => {
            list.remove_all();
            offered = choices(this._settings.get_strv(EXCLUDED), applications, search.text);
            for (const {program, application} of offered)
                list.append(programRow(program, application, {activatable: true}));
        };
        fill();
        search.connect('search-changed', fill);
        search.connect('stop-search', () => dialog.close());
        list.connect('row-activated', (_list, row) => {
            const {program} = offered[row.get_index()];
            this._settings.set_strv(EXCLUDED, withProgram(this._settings.get_strv(EXCLUDED), program, true));
            dialog.close();
        });
        dialog.present(this._window);
    }
}
