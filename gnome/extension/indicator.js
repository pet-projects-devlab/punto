import GObject from 'gi://GObject';
import St from 'gi://St';

import * as PanelMenu from 'resource:///org/gnome/shell/ui/panelMenu.js';
import * as PopupMenu from 'resource:///org/gnome/shell/ui/popupMenu.js';

const BRIGHT = 255;
const DIMMED = 110;

// The icon in the panel; its menu has the switch, the switch for the focused program, one line for a hint and the entry
// for the settings.
export const Indicator = GObject.registerClass(
class PuntoIndicator extends PanelMenu.Button {
    // onToggled(boolean) and onExcluded(boolean) when the user moved the switches, onSettings() for the settings.
    _init(icon, texts, {onToggled, onExcluded, onSettings}) {
        super._init(0.5, 'Punto');
        this._texts = texts;
        this._icon = new St.Icon({
            gicon: icon,
            style_class: 'system-status-icon',
        });
        this.add_child(this._icon);
        this._switch = new PopupMenu.PopupSwitchMenuItem(texts.enabled, false);
        this._switch.connect('toggled', (_item, on) => onToggled(on));
        this.menu.addMenuItem(this._switch);
        this._exception = new PopupMenu.PopupSwitchMenuItem('', false);
        this._exception.connect('toggled', (_item, on) => onExcluded(on));
        this.menu.addMenuItem(this._exception);
        this._hint = new PopupMenu.PopupMenuItem('', {reactive: false});
        this.menu.addMenuItem(this._hint);
        const settings = new PopupMenu.PopupMenuItem(texts.settings);
        settings.connect('activate', () => onSettings());
        this.menu.addMenuItem(settings);
    }

    // `state` comes from view().
    showState({bright, switchOn, switchUsable, hint, exception}) {
        this._icon.opacity = bright ? BRIGHT : DIMMED;
        this._switch.setToggleState(switchOn);
        this._switch.setSensitive(switchUsable);
        this._exception.visible = exception !== null;
        if (exception) {
            this._exception.label.text = this._texts.exception(exception.label);
            this._exception.setToggleState(exception.on);
        }
        this._hint.visible = hint !== null;
        this._hint.label.text = hint === null ? '' : this._texts[hint];
    }
});
