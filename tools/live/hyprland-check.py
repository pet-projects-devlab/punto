#!/usr/bin/python3
"""Runs in the Hyprland session of the machine under test; started by hyprland-setup.sh.

hyprland-check.py part...
  session     one Fcitx5 process with the group keyboard-us, keyboard-ru and, when Punto is installed, Punto loaded and one tray program,
              all of them started in this session
  first[/PAUSE]  one word converted in a new window of foot, PAUSE seconds after Fcitx5 has started
  variables   the session has no input method variables
  flags       the tray items name the flag of both layouts and Punto, each with a screenshot flag-LAYOUT: only that one shows whether
              the bar draws them
  hotkeys     10 times each hotkey in Kate: exactly one switch, the flag in the tray
  others      10 times each combination that must not switch, half of them in each layout
  PROGRAM     10 times each: a word converted, converted and undone and, but for foot, a selection and a number; PROGRAM is foot, kate,
              firefox, chromium, electron, kate-qt (with QT_IM_MODULE=fcitx) or chromium-x11 (as an X11 program, only the word);
              PROGRAM/ACTION does only word, undo, selection or number
  refused:PROGRAM    10 times each a selection and a number in a program that does not report its text: text and layout stay
  excluded:PROGRAM   the same with the program on the list of excluded programs: every line must fail
  exceptions  Chromium, or Kate where there is no Chromium, is excluded: 10 times nothing is converted there, 10 times foot converts
Every repeated check prints "N of 10"; the exit code is non-zero when something failed.
"""
import http.server
import json
import os
import pathlib
import shutil
import signal
import subprocess
import sys
import threading
import time

from evdev import UInput, ecodes as e

COUNT = 10
HOME = pathlib.Path.home()
SHOTS = HOME / 'shots'
NAMES = {'keyboard-us': 'punto-flag-us', 'keyboard-ru': 'punto-flag-ru'}
US, RU = NAMES
SETTINGS = HOME / '.config/fcitx5/conf/punto.conf'
URL = 'http://127.0.0.1:8099/'
PAGE = b'''<meta charset=utf-8><textarea id=a autofocus style="width:90%;height:300px"></textarea><script>
const send = () => fetch("/", {method: "POST", body: a.value}); a.focus(); a.oninput = send;
onkeydown = e => { if (e.key == "Escape") { a.value = ""; send(); } }</script>'''
failures = 0


def output(*command):
    return subprocess.run(command, capture_output=True, text=True).stdout.strip()


def bus(*call):
    """The answer of a D-Bus call. It never starts the program that is called."""
    text = output('busctl', '--user', '--auto-start=no', '--json=short', *call)
    return json.loads(text)['data'] if text else None


def fcitx(method, *arguments):
    return bus('call', 'org.fcitx.Fcitx5', '/controller', 'org.fcitx.Fcitx.Controller1', method, *arguments)


def layout():
    answer = fcitx('CurrentInputMethod')
    return answer[0] if answer else ''


def wait(condition, seconds=3.0):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.02)
    return False


def focused():
    """The program that has the focus for Fcitx5. A key that is typed before this goes past it."""
    for line in (fcitx('DebugInfo') or [''])[0].splitlines():
        if 'focus:1' in line:
            return line.partition('program:')[2].split(' ')[0]
    return ''


def began(process):
    """The time when a process started, in ticks since the start of the machine."""
    return int(pathlib.Path(f'/proc/{process}/stat').read_text().rpartition(')')[2].split()[19])


def use(name):
    fcitx('SetCurrentIM', 's', name)
    wait(lambda: layout() == name)


def report(name, good, total=COUNT, notes=()):
    global failures
    print(f'{"PASS" if good == total else "FAIL"}: {name}: {good} of {total}', flush=True)
    for note in notes[:3]:
        print('   ', note, flush=True)
    failures += good != total


class Keyboard:
    """One device for the whole run: the compositor needs a moment to pick up a new one."""

    def __init__(self):
        self.device = UInput({e.EV_KEY: range(1, 249)}, name='punto-live-check')
        time.sleep(1)

    def event(self, name, value):
        self.device.write(e.EV_KEY, e.ecodes['KEY_' + name.upper()], value)
        self.device.syn()
        time.sleep(0.02)

    def chord(self, *names):
        for name in names:
            self.event(name, 1)
        for name in reversed(names):
            self.event(name, 0)

    def type(self, text):
        for c in text:
            self.chord({' ': 'space', '-': 'minus'}.get(c, c))


class Page(http.server.BaseHTTPRequestHandler):
    value = ''

    def do_GET(self):
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.end_headers()
        self.wfile.write(PAGE)

    def do_POST(self):
        Page.value = self.rfile.read(int(self.headers['Content-Length'])).decode()
        self.send_response(204)
        self.end_headers()

    def log_message(self, *arguments):
        pass


class Program:
    """A program with one empty text field; take() gives its text and empties it."""

    def __init__(self, keyboard, name):
        self.keyboard, self.name = keyboard, name
        self.file = HOME / 'punto-check.txt'
        self.file.write_text('')
        self.web = name.startswith(('chromium', 'electron', 'firefox'))
        environment = dict(os.environ)
        if name.startswith('kate'):
            command = ['kate', '-n', str(self.file)]
            if name == 'kate-qt':
                environment['QT_IM_MODULE'] = 'fcitx'
        elif name.startswith('chromium'):
            command = [shutil.which('chromium') or 'chromium-browser', '--user-data-dir=/tmp/punto-chromium', '--no-first-run', '--password-store=basic', URL]
            command[1:1] = ['--ozone-platform=x11'] if name == 'chromium-x11' else []
        elif name == 'firefox':
            snap = HOME / 'snap/firefox/common'
            confined = os.path.exists('/snap/bin/firefox')      # it sees only its own folders and refuses to start from a service such as sshd
            profile = snap / 'punto-firefox' if confined else pathlib.Path('/tmp/punto-firefox')
            profile.mkdir(parents=True, exist_ok=True)
            command = ['firefox', '--profile', str(profile), '--no-remote', URL]
            command[:0] = ['systemd-run', '--user', '--scope', '--quiet'] if confined else []
        elif name == 'electron':
            folder = HOME / 'punto-electron'
            folder.mkdir(exist_ok=True)
            (folder / 'package.json').write_text('{"name": "punto-electron", "main": "main.js"}')
            (folder / 'main.js').write_text('const {app, BrowserWindow} = require("electron");'
                                            f'app.whenReady().then(() => new BrowserWindow().loadURL("{URL}"))')
            command = ['electron', str(folder)]
        elif name == 'foot':
            command = ['foot', 'sh', '-c', f'cat >{self.file}']
        else:
            sys.exit(__doc__)
        self.process = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=environment, start_new_session=True)
        wait(lambda: 'class' in self.window(), 20)
        if name == 'foot':
            if not wait(lambda: focused() == 'foot', 10):
                print(f'    Fcitx5 does not see foot, the focus is on {focused()!r}', flush=True)
            return
        time.sleep(4 if self.web else 1.5)
        for _ in range(10):     # until the field takes text
            keyboard.type('a')
            if self.take():
                break
            time.sleep(1)

    def window(self):
        try:
            return json.loads(output('hyprctl', '-j', 'activewindow'))
        except ValueError:
            return {}

    def take(self):
        if self.web:
            time.sleep(0.15)
            text = Page.value
            self.keyboard.chord('esc')
            wait(lambda: Page.value == '', 1)
        elif self.name == 'foot':
            old = len(self.file.read_text())
            self.keyboard.chord('enter')
            wait(lambda: len(self.file.read_text()) > old, 1)
            text = self.file.read_text()[old:].rstrip('\n')
        else:
            old = self.file.stat().st_mtime_ns
            self.keyboard.chord('leftctrl', 's')
            wait(lambda: self.file.stat().st_mtime_ns != old, 1.5)
            text = self.file.read_text().rstrip('\n')
            self.keyboard.chord('leftctrl', 'a')
            self.keyboard.chord('delete')
        return text

    def close(self):
        os.killpg(self.process.pid, signal.SIGTERM)
        try:
            self.process.wait(3)
        except subprocess.TimeoutExpired:       # it may ask whether to save
            os.killpg(self.process.pid, signal.SIGKILL)
            self.process.wait()
        wait(lambda: 'class' not in self.window(), 5)


def tray_property(program, key):
    """A property of the tray item whose Id begins with the name of the program."""
    items = bus('get-property', 'org.kde.StatusNotifierWatcher', '/StatusNotifierWatcher', 'org.kde.StatusNotifierWatcher',
                'RegisteredStatusNotifierItems') or []
    for item in items:
        name, _, path = item.partition('/')
        identity = bus('get-property', name, '/' + path, 'org.kde.StatusNotifierItem', 'Id') or ''
        if identity.lower().startswith(program):
            return bus('get-property', name, '/' + path, 'org.kde.StatusNotifierItem', key)
    return None


def tray_icon():
    return tray_property('fcitx', 'IconName')


def screenshot(name):
    SHOTS.mkdir(exist_ok=True)
    subprocess.run(['grim', str(SHOTS / f'{name}.png')], capture_output=True, timeout=20)


def session():
    problems = []
    installed = pathlib.Path('/usr/share/fcitx5/addon/punto.conf').exists()
    hyprland = output('pgrep', '-xo', 'Hyprland')
    for name, expected in (('fcitx5', 1), ('punto', int(installed))):
        found = output('pgrep', '-u', str(os.getuid()), '-x', name).split()
        if len(found) != expected:
            problems.append(f'{len(found)} processes of {name} instead of {expected}')
        if any(began(process) < began(hyprland) for process in found):
            problems.append(f'{name} is older than this session')
    group = fcitx('CurrentInputMethodGroup') or ['']
    items = fcitx('InputMethodGroupInfo', 's', group[0]) or ['', []]
    names = [item[0] for item in items[1]]
    if names != [US, RU]:
        problems.append(f'group {group[0]!r} has {names}')
    if installed and not any(addon[0] == 'punto' and addon[5] for addon in (fcitx('GetAddonsV2') or [[]])[0]):
        problems.append('Fcitx5 has not loaded Punto')
    failed = output('systemctl', '--user', '--failed', '--no-legend', '--plain', 'fcitx5-setup*', 'app-*fcitx*', 'app-punto*')
    problems += [f'failed unit: {failed}'] if failed else []
    kind = 'uwsm' if output('systemctl', '--user', 'is-active', 'wayland-wm@*.service') == 'active' else 'plain'
    report(f'One Fcitx5 after a Hyprland login ({kind} session)', int(not problems), 1, problems)


def first(keyboard, pause=0.0):
    time.sleep(pause)
    program = Program(keyboard, 'foot')
    good, notes = act(program, 'word', count=1)
    report(f'The first word after the login, after {pause:g} s', good, 1, notes)
    program.close()


def variables():
    found = [f'{name}={value}' for name, value in os.environ.items() if name.endswith('_IM_MODULE') or name == 'XMODIFIERS']
    report('No input method variables in the session', int(not found), 1, [' '.join(found)])


def flags(keyboard):
    program = Program(keyboard, 'foot')
    good, notes = 0, []
    use(US)
    for name, icon in NAMES.items():
        shown = wait(lambda: layout() == name and tray_icon() == icon)
        time.sleep(0.7)
        screenshot(f'flag-{name}')
        good += shown
        notes += [] if shown else [f'{layout()}, icon {tray_icon()}']
        keyboard.chord('leftctrl', 'leftshift')
    report('Flag and icon show in a bar (whether it draws them: see the screenshots flag-*)', good, 2, notes)
    if pathlib.Path('/usr/bin/punto').exists():
        icon = tray_property('punto', 'ToolTip')
        report('The tray has the icon of Punto', int(bool(icon)), 1, [repr(icon)])
    program.close()


def hotkeys(keyboard):
    program = Program(keyboard, 'kate')
    for keys, title in ((('leftctrl', 'leftshift'), 'Left Ctrl+Left Shift'), (('leftshift', 'leftctrl'), 'Left Shift+Left Ctrl'),
                        (('leftmeta', 'space'), 'Super+Space')):
        good, notes = 0, []
        use(US)
        for i in range(COUNT):
            before = layout()
            other = RU if before == US else US
            keyboard.chord(*keys)
            switched = wait(lambda: layout() == other)
            icon = switched and wait(lambda: tray_icon() == NAMES[other])
            time.sleep(0.4)     # a second switcher would switch back
            if switched and icon and layout() == other:
                good += 1
            else:
                notes.append(f'{i + 1}: {before} -> {layout()}, icon {tray_icon()}')
        report(f'Hotkeys switch the layout on Hyprland ({title})', good, notes=notes)
    text = program.take()
    report('Hotkeys type nothing', int(text == ''), 1, [repr(text)] if text else [])
    program.close()


def others(keyboard):
    program = Program(keyboard, 'kate')
    use(US)
    keyboard.chord('leftctrl', 'leftshift')     # the keys arrive: a hotkey does switch
    report('A hotkey switches before the other combinations', int(wait(lambda: layout() == RU)), 1)
    for keys in (('leftctrl', 'leftshift', 't'), ('leftctrl', 'leftshift', 'pause'), ('leftctrl', 'space'), ('leftshift',)):
        good, notes = 0, []
        for i in range(COUNT):
            before = (US, RU)[i % 2]
            use(before)
            keyboard.chord(*keys)
            time.sleep(0.4)
            if layout() == before:
                good += 1
            else:
                notes.append(f'{i + 1}: {before} -> {layout()}')
        report(f'Other combinations do not switch on Hyprland ({"+".join(keys)})', good, notes=notes)
        keyboard.chord('esc')
    program.close()


SELECT = ('leftshift', 'home')
ACTIONS = {     # text typed on US, keys, expected text, expected layout
    'word': ('ghbdtn', [('pause',)], 'привет', RU),
    'undo': ('ghbdtn', [('pause',), RU, 0.2, ('pause',)], 'ghbdtn', US),   # RU: the first Pause must have converted
    'selection': ('ghbdtn vbh', [0.15, SELECT, 0.2, ('leftshift', 'pause')], 'привет мир', RU),
    'number': ('247-23', [0.15, SELECT, 0.2, ('leftctrl', 'leftshift', 'pause')], 'Two hundred forty-seven dollars 23 cents', US),
}


def act(program, action, expected=None, count=COUNT):
    text, steps, result, end = ACTIONS[action]
    result, end = expected or (result, end)
    good, notes = 0, []
    for i in range(count):
        use(US)
        program.keyboard.type(text)
        converted = True
        for step in steps:
            if isinstance(step, float):
                time.sleep(step)
            elif step == RU:
                converted = wait(lambda: layout() == RU, 1)
            else:
                program.keyboard.chord(*step)
        wait(lambda: layout() == end, 1)
        time.sleep(0.25)
        if i == 0:
            screenshot(f'{program.name}-{action}')
        found = program.take(), layout()
        if converted and found == (result, end):
            good += 1
        else:
            notes.append(f'{i + 1}: {found[0]!r}, {found[1]}' + ('' if converted else ', the first Pause did nothing'))
    return good, notes


def refused(keyboard, name):
    program = Program(keyboard, name)
    for action in ('selection', 'number'):
        good, notes = act(program, action, (ACTIONS[action][0], US))
        report(f'A refused action leaves text and layout ({name}, {action})', good, notes=notes)
    program.close()


def convert(keyboard, name, only=None):
    program = Program(keyboard, name)
    window = program.window()
    print(f'    {name}: class {window.get("class")}, X11 program: {window.get("xwayland")}', flush=True)
    scenario = 'X11 program on Hyprland' if name == 'chromium-x11' else 'Punto converts on Hyprland'
    for action in [only] if only else ACTIONS:
        if (name == 'foot' and action in ('selection', 'number')) or (name == 'chromium-x11' and action != 'word' and not only):
            continue
        good, notes = act(program, action)
        report(f'{scenario} ({name}, {action})', good, notes=notes)
    program.close()


class Excluded:
    """The program is on the list of excluded programs while this lasts."""

    def __init__(self, name):
        self.name = {'kate': 'org.kde.kate', 'kate-qt': 'org.kde.kate', 'electron': 'punto-electron', 'chromium-x11': 'chromium'}.get(name, name)

    def __enter__(self):
        self.old = SETTINGS.read_text() if SETTINGS.exists() else None
        SETTINGS.parent.mkdir(exist_ok=True)
        SETTINGS.write_text((self.old or '') + f'\n[ExcludedPrograms]\n0={self.name}\n')
        fcitx('ReloadAddonConfig', 's', 'punto')

    def __exit__(self, *exception):
        if self.old is None:
            SETTINGS.unlink()
        else:
            SETTINGS.write_text(self.old)
        fcitx('ReloadAddonConfig', 's', 'punto')


def exceptions(keyboard):
    name = 'chromium' if shutil.which('chromium') or shutil.which('chromium-browser') else 'kate'
    program = Program(keyboard, name)
    with Excluded(focused()):       # the name differs between the distributions
        good, notes = act(program, 'word', ('ghbdtn', US))
        report(f'Exceptions work on Hyprland (nothing is converted in the excluded {name})', good, notes=notes)
        program.close()
        program = Program(keyboard, 'foot')
        good, notes = act(program, 'word')
        report('Exceptions work on Hyprland (foot still converts)', good, notes=notes)
        program.close()


parts = sys.argv[1:]
if not parts:
    sys.exit(__doc__)
keys = Keyboard() if set(parts) - {'session', 'variables'} else None
server = http.server.ThreadingHTTPServer(('127.0.0.1', 8099), Page)
threading.Thread(target=server.serve_forever, daemon=True).start()
for part in parts:
    if part in ('session', 'variables'):
        globals()[part]()
    elif part.startswith('first'):
        first(keys, float(part.partition('/')[2] or 0))
    elif part in ('flags', 'hotkeys', 'others', 'exceptions'):
        globals()[part](keys)
    elif part.startswith('refused:'):
        refused(keys, part.partition(':')[2])
    elif part.startswith('excluded:'):
        with Excluded(part.partition(':')[2]):
            convert(keys, part.partition(':')[2])
    else:
        convert(keys, *part.split('/'))
sys.exit(failures != 0)
