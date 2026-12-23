import Gio from 'gi://Gio';
import GObject from 'gi://GObject';
import St from 'gi://St';

import * as PanelMenu from 'resource:///org/gnome/shell/ui/panelMenu.js';
import * as PopupMenu from 'resource:///org/gnome/shell/ui/popupMenu.js';

const BRIGHT = 255;
const DIMMED = 110;

// The icon in the panel; its menu has the switch and one line for a hint.
export const Indicator = GObject.registerClass(
class PuntoIndicator extends PanelMenu.Button {
    // onToggled(boolean) when the user moved the switch.
    _init(iconFile, texts, onToggled) {
        super._init(0.5, 'Punto');
        this._texts = texts;
        this._icon = new St.Icon({
            gicon: Gio.FileIcon.new(iconFile),
            style_class: 'system-status-icon',
        });
        this.add_child(this._icon);
        this._switch = new PopupMenu.PopupSwitchMenuItem(texts.enabled, false);
        this._switch.connect('toggled', (_item, on) => onToggled(on));
        this.menu.addMenuItem(this._switch);
        this._hint = new PopupMenu.PopupMenuItem('', {reactive: false});
        this.menu.addMenuItem(this._hint);
    }

    // `state` comes from view().
    showState({bright, switchOn, switchUsable, hint}) {
        this._icon.opacity = bright ? BRIGHT : DIMMED;
        this._switch.setToggleState(switchOn);
        this._switch.setSensitive(switchUsable);
        this._hint.visible = hint !== null;
        this._hint.label.text = hint === null ? '' : this._texts[hint];
    }
});
