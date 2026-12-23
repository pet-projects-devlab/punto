import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';

import {Indicator} from './indicator.js';
import {EngineLink} from './link.js';
import {programName} from './program.js';
import {Reviver} from './reviver.js';
import {missing, reactivate, switchTo} from './sources.js';
import {texts} from './texts.js';
import {view} from './view.js';

export default class PuntoExtension extends Extension {
    enable() {
    }

    disable() {
    }
}
