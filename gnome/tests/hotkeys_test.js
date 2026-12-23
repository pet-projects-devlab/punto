import {ACTIONS, recorded, resetState, shown, without} from '../extension/hotkeys.js';
import {equal, test} from './harness.js';

const DEFAULTS = {
    'convert-word': ['Pause'],
    'convert-selection': ['<Shift>Pause'],
    'invert-case': ['<Alt>Pause'],
    'transliterate': ['<Control>Pause', '<Control>Break'],
    'number-to-words': ['<Control><Shift>Pause', '<Control><Shift>Break'],
};
const NONE = Object.fromEntries(ACTIONS.map(action => [action, []]));

// `hotkey` is written as `ctrl+shift+K`, with the key name of GDK at the end.
function record(action, hotkey, lists = NONE) {
    const parts = hotkey.split('+');
    const name = parts.pop();
    return recorded(action, name, Object.fromEntries(parts.map(part => [part, true])), lists);
}

test('Entries are shown as hotkeys', () => {
    equal(shown(['<Control>Pause', '<Control>Break', '<super>Cyrillic_el', '<Super>k', '<Shift><Control>F9', '<Foo>x', '']),
        ['Ctrl+Pause', 'Super+K', 'Ctrl+Shift+F9', '<Foo>x'], 'hotkeys');
    equal(shown(['<Primary><ALT>K', '<ctrl><alt>Cyrillic_EL', '<Super', '<Super>', 'Scroll_Lock']),
        ['Ctrl+Alt+K', '<Super', '<Super>', 'Scroll Lock'], 'other spellings');
    equal(shown(['<Control>No_Key', '<Control>F9'], name => name !== 'No_Key'), ['<Control>No_Key', 'Ctrl+F9'], 'unknown key');
});

test('Deleted hotkey takes all its entries', () => {
    const list = ['<Super>k', 'F9', '<Super>Cyrillic_el', '<Super>Cyrillic_EL'];
    const rest = without(list, 'Super+K');
    equal(rest, ['F9'], 'without Super+K');
    equal(without(rest, 'F9'), [], 'without F9');
    equal(list.length, 4, 'the list itself');
    equal(without(['<Control>No_Key', 'F9'], '<Control>No_Key', name => name !== 'No_Key'), ['F9'], 'unknown key');
});

test('Keys that are accepted and refused', () => {
    for (const [hotkey, entry] of [['Pause', 'Pause'], ['shift+Scroll_Lock', '<Shift>Scroll_Lock'], ['Insert', 'Insert'],
        ['F35', 'F35'], ['super+k', '<Super>k'], ['ctrl+shift+K', '<Control><Shift>k']])
        equal(record('convert-selection', hotkey).entries?.[0], entry, hotkey);
    for (const hotkey of ['k', 'shift+K', 'Return', 'BackSpace', 'shift+ISO_Left_Tab', 'ctrl+1', 'ctrl+Escape', 'ctrl+Left',
        'F36', 'Cyrillic_el', 'ctrl+Cyrillic_io'])
        equal(record('convert-selection', hotkey), {refused: 'key'}, hotkey);
    equal(recorded('convert-selection', null, {}, NONE), {refused: 'key'}, 'key without a name');
});

test('Last word takes no modifiers but Shift', () => {
    equal(record('convert-word', 'F12'), {entries: ['F12']}, 'F12');
    equal(record('convert-word', 'shift+F12'), {entries: ['<Shift>F12']}, 'Shift+F12');
    for (const hotkey of ['ctrl+F12', 'alt+Pause', 'super+k'])
        equal(record('convert-word', hotkey), {refused: 'modifier'}, hotkey);
    equal(record('convert-word', 'k'), {refused: 'key'}, 'k');
});

test('Modifier alone is not a hotkey', () => {
    for (const name of ['Shift_L', 'Control_R', 'Alt_L', 'Super_L', 'Meta_L', 'Hyper_L', 'ISO_Level3_Shift', 'Caps_Lock',
        'Shift_Lock', 'Num_Lock', 'Mode_switch', 'ISO_Next_Group'])
        equal(record('convert-word', name), null, name);
});

test('Letter is stored for both layouts', () => {
    const superK = {entries: ['<Super>k', '<Super>Cyrillic_el', '<Super>Cyrillic_EL']};
    // The capital letters without Shift: Caps Lock is on.
    for (const name of ['k', 'Cyrillic_el', 'K', 'Cyrillic_EL'])
        equal(record('convert-selection', `super+${name}`), superK, name);
    for (const name of ['K', 'Cyrillic_EL']) {
        equal(record('convert-selection', `ctrl+shift+${name}`), {entries: [
            '<Control><Shift>k', '<Control><Shift>Cyrillic_el', '<Control><Shift>Cyrillic_EL']}, `Ctrl+Shift and ${name}`);
    }
    equal(record('convert-selection', 'super+shift+alt+ctrl+F1').entries, ['<Control><Alt><Shift><Super>F1'], 'order');
});

test('Pause with Ctrl is stored like the default', () => {
    equal(record('transliterate', 'ctrl+Break'), {entries: DEFAULTS['transliterate']}, 'Ctrl');
    equal(record('transliterate', 'ctrl+shift+Break'), {entries: DEFAULTS['number-to-words']}, 'Ctrl and Shift');
    equal(record('transliterate', 'shift+Pause'), {entries: ['<Shift>Pause']}, 'Shift');
});

test('Used hotkey is refused', () => {
    equal(record('convert-word', 'shift+Pause', DEFAULTS), {refused: 'used', by: 'convert-selection'}, 'another action');
    equal(record('transliterate', 'ctrl+Pause', DEFAULTS), {refused: 'used', by: 'transliterate'}, 'the same action');
    // Under the other name of the key.
    equal(record('invert-case', 'ctrl+Break', {...NONE, 'transliterate': ['<Control>Pause']}),
        {refused: 'used', by: 'transliterate'}, 'Break');
    equal(record('invert-case', 'super+k', {...NONE, 'transliterate': ['<super>Cyrillic_EL']}),
        {refused: 'used', by: 'transliterate'}, 'Russian letter');
});

test('Reset is offered and checked', () => {
    const state = changed => resetState('transliterate', {...DEFAULTS, ...changed}, DEFAULTS);
    equal(state({'transliterate': ['<Control>Break', '<Control>Pause']}), {offered: false, usedBy: null}, 'other order');
    equal(state({'transliterate': ['F9']}), {offered: true, usedBy: null}, 'possible');
    equal(state({'transliterate': ['F9'], 'invert-case': ['<Control>Pause']}),
        {offered: true, usedBy: 'invert-case'}, 'used');
});
