// The setup command: its rules, and the built program with settings of its own in a temporary folder.
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';

import {setUp, undo} from '../setup/setup.js';
import {equal, test} from './harness.js';

const PUNTO = 'punto@devlab.by', OTHER = 'other@example.org';
const SOURCES = ['org.gnome.desktop.input-sources', 'sources'];
const ENABLED = ['org.gnome.shell', 'enabled-extensions'];
const DISABLED = ['org.gnome.shell', 'disabled-extensions'];
const EXTENSIONS_OFF = ['org.gnome.shell', 'disable-user-extensions'];

// 'punto-us, ru' for the program: [['ibus', 'punto-us'], ['xkb', 'ru']].
function sources(names) {
    return names.split(', ').filter(name => name).map(name => [name.startsWith('punto-') ? 'ibus' : 'xkb', name]);
}

function table(change, cases) {
    for (const [before, after] of cases)
        equal(change({sources: sources(before), enabled: [], disabled: []}).sources, sources(after), before);
}

// The two schemas of GNOME with the keys the program uses.
const SCHEMAS = `<schemalist>
<schema id="org.gnome.desktop.input-sources" path="/org/gnome/desktop/input-sources/">
  <key name="sources" type="a(ss)"><default>[]</default></key>
</schema>
<schema id="org.gnome.shell" path="/org/gnome/shell/">
  <key name="enabled-extensions" type="as"><default>[]</default></key>
  <key name="disabled-extensions" type="as"><default>[]</default></key>
  <key name="disable-user-extensions" type="b"><default>false</default></key>
</schema></schemalist>`;

// An account with settings of its own. A package build runs the tests as root, whom the program refuses.
class Account {
    constructor() {
        this.folder = GLib.dir_make_tmp('punto-setup-XXXXXX');
        GLib.file_set_contents(`${this.folder}/test.gschema.xml`, SCHEMAS);
        this.user = [];
        this.call('glib-compile-schemas', this.folder);
        if (new Gio.Credentials().get_unix_user() === 0) {
            this.call('chown', '-R', '65534:65534', this.folder);
            this.user = ['setpriv', '--reuid=65534', '--regid=65534', '--clear-groups'];
        }
    }

    call(...command) {
        const launcher = new Gio.SubprocessLauncher(
            {flags: Gio.SubprocessFlags.STDOUT_PIPE | Gio.SubprocessFlags.STDERR_PIPE});
        for (const [name, value] of Object.entries({HOME: this.folder, XDG_CONFIG_HOME: this.folder,
            GSETTINGS_SCHEMA_DIR: this.folder, GSETTINGS_BACKEND: 'keyfile'}))
            launcher.setenv(name, value, true);
        const process = launcher.spawnv([...this.user, ...command]);
        const [, out, error] = process.communicate_utf8(null, null);
        return {status: process.get_exit_status(), out: out.trim(), error: error.trim()};
    }

    get(key) {
        return this.call('gsettings', 'get', ...key).out;
    }

    set(key, value) {
        equal(this.call('gsettings', 'set', ...key, value), {status: 0, out: '', error: ''}, `set ${key}`);
    }

    state() {
        return [SOURCES, ENABLED, DISABLED, EXTENSIONS_OFF].map(key => this.get(key));
    }

    setup(...options) {
        return this.call(GLib.getenv('PUNTO_GNOME_SETUP'), ...options);
    }

    remove() {
        this.user = [];
        this.call('rm', '-rf', this.folder);
    }
}

function withAccount(body) {
    const account = new Account();
    try {
        body(account);
    } finally {
        account.remove();
    }
}

const DONE = {status: 0, out: 'Punto is set up. Log out and in again to start using it.', error: ''};

test('Setup replaces the two input sources', () => withAccount(account => {
    account.set(SOURCES, "[('xkb', 'us'), ('xkb', 'ru')]");
    equal(account.setup(), DONE, 'output');
    equal(account.get(SOURCES), "[('ibus', 'punto-us'), ('ibus', 'punto-ru')]", 'sources');
    equal(account.get(ENABLED), `['${PUNTO}']`, 'enabled extensions');
}));

test('Setup keeps other input sources', () => table(setUp, [
    ['ru, de, us', 'punto-ru, de, punto-us'],
    ['us+intl', 'us+intl, punto-us, punto-ru'],
    ['', 'punto-us, punto-ru'],
    ['us, punto-us, ru', 'punto-us, punto-ru'],
    ['punto-us, de, us, ru', 'punto-us, de, punto-ru'],
    ['ru, de, punto-ru', 'punto-ru, de, punto-us'],
]));

test('Setup turns the extension on', () => withAccount(account => {
    account.set(ENABLED, `['${OTHER}']`);
    account.set(DISABLED, `['${PUNTO}', 'third@example.org']`);
    equal(account.setup(), DONE, 'output');
    equal(account.get(ENABLED), `['${OTHER}', '${PUNTO}']`, 'enabled extensions');
    equal(account.get(DISABLED), "['third@example.org']", 'disabled extensions');
}));

test('Second setup changes nothing', () => withAccount(account => {
    account.set(SOURCES, "[('xkb', 'ru'), ('xkb', 'de')]");
    account.setup();
    const first = account.state();
    equal(first[0], "[('ibus', 'punto-ru'), ('xkb', 'de'), ('ibus', 'punto-us')]", 'sources');
    equal(account.setup(), DONE, 'output');
    equal(account.state(), first, 'settings');
}));

test('Undo brings the layouts back', () => {
    withAccount(account => {
        account.set(SOURCES, "[('ibus', 'punto-ru'), ('xkb', 'de'), ('ibus', 'punto-us')]");
        account.set(ENABLED, `['${PUNTO}', '${OTHER}']`);
        equal(account.setup('--undo'),
            {status: 0, out: 'The setup of Punto is undone. Log out and in again.', error: ''}, 'output');
        equal(account.get(SOURCES), "[('xkb', 'ru'), ('xkb', 'de'), ('xkb', 'us')]", 'sources');
        equal(account.get(ENABLED), `['${OTHER}']`, 'enabled extensions');
    });
    table(undo, [
        ['us, de, punto-us, punto-ru', 'us, de, ru'],
        ['punto-us, de, us', 'us, de'],
        ['us+intl, punto-us', 'us+intl, us'],
    ]);
});

test('Undo without a setup changes nothing', () => {
    const before = {sources: sources('us, ru'), enabled: [OTHER], disabled: [PUNTO]};
    equal(undo(before), before);
});

test('Setup reports extensions turned off', () => withAccount(account => {
    account.set(EXTENSIONS_OFF, 'true');
    const {status, out} = account.setup();
    equal([status, out.split('\n')], [0, [DONE.out,
        'GNOME extensions are turned off. Turn them on, or Punto will not switch the layout: '
        + 'gsettings set org.gnome.shell disable-user-extensions false']], 'output');
    equal(account.state(), ["[('ibus', 'punto-us'), ('ibus', 'punto-ru')]", `['${PUNTO}']`, '@as []', 'true'], 'settings');
}));

test('Setup reports settings that were not saved', () => {
    for (const [options, before] of [[[], "[('xkb', 'us')]"], [['--undo'], "[('ibus', 'punto-us')]"]]) {
        withAccount(account => {
            account.set(SOURCES, before);
            account.call('chmod', '-R', 'a-w', account.folder);
            const {status, out, error} = account.setup(...options);
            equal([status, out, error.includes('could not be saved')], [1, '', true], `output with [${options}]`);
            equal(account.get(SOURCES), before, 'sources');
            account.call('chmod', '-R', 'u+w', account.folder);
        });
    }
});

// The refusal of root is checked with the installed package.
test('Setup refuses root and unknown options', () => withAccount(account => {
    const before = account.state();
    for (const options of [['--foo'], ['--undo', '--foo']]) {
        const {status, out, error} = account.setup(...options);
        equal([status, out, error.startsWith('Usage: punto-gnome-setup [--undo]')], [2, '', true], `${options}`);
    }
    equal(account.state(), before, 'settings');
    const {status, out, error} = account.setup('--help');
    equal([status, out.startsWith('Usage: punto-gnome-setup [--undo]'), error], [0, true, ''], '--help');
}));
