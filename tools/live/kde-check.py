#!/usr/bin/python3
"""Runs in the Plasma session of the machine under test; started by kde-setup.sh.

kde-check.py part...
  session   one Fcitx5 process, started by KWin on Wayland, with the group keyboard-us, keyboard-ru; a Wayland session has no input
            method variables
  state     KDE does not switch layouts: KWin has only the layout us, no grp: option, no changed shortcut of the layout switcher
  flags     the tray item of Fcitx5 names the flag of both layouts, each with a screenshot flag-LAYOUT: only that one shows
            whether Plasma found the icon
  hotkeys   10 times each hotkey in Kate: exactly one switch, the flag in the tray, the name in the screen centre; a
            screenshot after the first ones
  others    10 times each combination that must not switch, half of them in each layout
  convert   10 times ghbdtn and Pause in Kate, needs Punto
  number    10 times 247-23 selected and Ctrl+Shift+Pause in Kate, half of them in each layout, needs Punto
  punto     Fcitx5 has loaded Punto and the tray program runs and is on, with a screenshot
  unsaved   opens Kate, types a text and leaves it unsaved; the part "saved" of a later run continues it, saves and compares
Every repeated check prints "N of 10"; the exit code is non-zero when something failed.
"""
import json
import os
import pathlib
import subprocess
import sys
import time

from evdev import UInput, ecodes as e

COUNT = 10
SHOTS = pathlib.Path.home() / 'shots'
NAMES = {'keyboard-us': 'punto-flag-us', 'keyboard-ru': 'punto-flag-ru'}
KDE_SWITCHER = 'KDE Keyboard Layout Switcher'
VARIABLES = ('GTK_IM_MODULE', 'QT_IM_MODULE', 'XMODIFIERS', 'CLUTTER_IM_MODULE', 'SDL_IM_MODULE')
UNSAVED = pathlib.Path.home() / 'punto-unsaved.txt'
failures = 0


def output(*command):
    return subprocess.run(command, capture_output=True, text=True).stdout.strip()


def bus(*call):
    """The answer of a D-Bus call. It never starts the program that is called: only KWin may start Fcitx5."""
    text = output('busctl', '--user', '--auto-start=no', '--json=short', *call)
    return json.loads(text)['data'] if text else None


def fcitx(method, *arguments):
    return bus('call', 'org.fcitx.Fcitx5', '/controller', 'org.fcitx.Fcitx.Controller1', method, *arguments)


def layout():
    answer = fcitx('CurrentInputMethod')
    return answer[0] if answer else ''


def wait(condition, seconds=3):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.05)
    return False


def report(name, good, total=COUNT, notes=()):
    global failures
    print(f'{"PASS" if good == total else "FAIL"}: {name}: {good} of {total}', flush=True)
    for note in notes:
        print('   ', note, flush=True)
    failures += good != total


class Keyboard:
    """One device for the whole run: the compositor needs a moment to pick up a new one."""

    def __init__(self):
        self.device = UInput({e.EV_KEY: range(1, 249)}, name='punto-live-check')
        time.sleep(1.5)

    def event(self, name, value):
        self.device.write(e.EV_KEY, e.ecodes['KEY_' + name.upper()], value)
        self.device.syn()
        time.sleep(0.015)

    def chord(self, *names):
        for name in names:
            self.event(name, 1)
        if len(names) > 1:
            time.sleep(0.05)
        for name in reversed(names):
            self.event(name, 0)

    def type(self, text):
        for c in text:
            self.chord({' ': 'space', '-': 'minus'}.get(c, c))


class Kate:
    def __init__(self):
        subprocess.run(['pkill', '-x', 'kate'])
        time.sleep(0.5)
        self.file = pathlib.Path.home() / 'punto-check.txt'
        self.file.write_text('')
        self.log = open('/tmp/kate.log', 'w')
        self.process = subprocess.Popen(['kate', '-n', str(self.file)], stdout=self.log, stderr=self.log)
        # Fcitx5 has a current input method only when a text field has the focus.
        if not wait(lambda: layout() != '', 25):
            print('    Kate has no input context', flush=True)
        time.sleep(2)

    def text(self, keyboard):
        old = self.file.stat().st_mtime_ns
        keyboard.chord('leftctrl', 's')
        wait(lambda: self.file.stat().st_mtime_ns != old, 2)
        return self.file.read_text().rstrip('\n')

    def close(self):
        self.process.terminate()
        self.process.wait()


def screenshot(name):
    SHOTS.mkdir(exist_ok=True)
    subprocess.run(['spectacle', '-b', '-n', '-f', '-o', str(SHOTS / f'{name}.png')], capture_output=True, timeout=20)


def tray_property(program, key):
    """A property of the tray item whose Id begins with the name of the program."""
    items = bus('get-property', 'org.kde.StatusNotifierWatcher', '/StatusNotifierWatcher', 'org.kde.StatusNotifierWatcher',
                'RegisteredStatusNotifierItems') or []
    for item in items:
        name, _, path = item.partition('/')
        prop = lambda key: bus('get-property', name, '/' + path, 'org.kde.StatusNotifierItem', key)
        if (prop('Id') or '').lower().startswith(program):
            return prop(key)
    return None


def tray_icon():
    return tray_property('fcitx', 'IconName')


def session():
    problems = []
    pids = output('pgrep', '-u', str(os.getuid()), '-x', 'fcitx5').split()
    if len(pids) != 1:
        problems.append(f'{len(pids)} Fcitx5 processes')
    for pid in pids:
        parent = output('ps', '-o', 'comm=', '-p', output('ps', '-o', 'ppid=', '-p', pid).strip())
        if os.environ.get('XDG_SESSION_TYPE') != 'x11' and parent != 'kwin_wayland':
            problems.append(f'its parent is {parent}, not kwin_wayland')
    group = fcitx('CurrentInputMethodGroup') or ['']
    items = fcitx('InputMethodGroupInfo', 's', group[0]) or ['', []]
    names = [item[0] for item in items[1]]
    if names != ['keyboard-us', 'keyboard-ru']:
        problems.append(f'group {group[0]!r} has {names}')
    if os.environ.get('XDG_SESSION_TYPE') == 'wayland':
        problems += [f'{name}={os.environ[name]} is set' for name in VARIABLES if os.environ.get(name)]
    report('Fcitx5 runs after login', int(not problems), 1, problems)


def hotkeys(keyboard):
    kate = Kate()
    # The popup is a method call to Plasma, seen by a monitor of the bus.
    monitor_log = pathlib.Path('/tmp/kde-check-osd.log')
    monitor = subprocess.Popen(['dbus-monitor', '--session', "interface='org.kde.osdService',member='kbdLayoutChanged'"],
                               stdout=open(monitor_log, 'w'), stderr=subprocess.DEVNULL)
    time.sleep(1)
    popups = lambda: [l.split('"')[1] for l in monitor_log.read_text().splitlines() if l.strip().startswith('string "') and 'string ":' not in l]
    for keys, title in ((('leftctrl', 'leftshift'), 'Left Ctrl+Left Shift'), (('leftshift', 'leftctrl'), 'Left Shift+Left Ctrl'),
                        (('leftmeta', 'space'), 'Super+Space')):
        good, notes = 0, []
        fcitx('SetCurrentIM', 's', 'keyboard-us')
        time.sleep(1.5)
        for i in range(COUNT):
            before, shown = layout(), len(popups())
            keyboard.chord(*keys)
            other = 'keyboard-ru' if before == 'keyboard-us' else 'keyboard-us'
            switched = wait(lambda: layout() == other)
            icon = switched and wait(lambda: tray_icon() == NAMES[other])
            popup = switched and wait(lambda: len(popups()) > shown)
            if i < 2:
                time.sleep(0.2)
                screenshot(f'{title}-{other}'.replace(' ', ''))
            else:
                time.sleep(0.3)
            # a second switcher would switch back or show a second popup
            once = layout() == other and len(popups()) == shown + 1
            if switched and icon and popup and once:
                good += 1
            else:
                notes.append(f'{i + 1}: {before} -> {layout()}, icon {tray_icon()}, popup {popups()[shown:]}')
            time.sleep(0.6)
        report(f'Hotkeys switch the layout ({title})', good, notes=notes + [f'popup texts: {sorted(set(popups()))}'])
    left = kate.text(keyboard)
    report('Hotkeys type nothing', int(left == ''), 1, [repr(left)] if left else [])
    monitor.terminate()
    kate.close()


def others(keyboard):
    kate = Kate()
    fcitx('SetCurrentIM', 's', 'keyboard-us')
    time.sleep(0.5)
    keyboard.chord('leftmeta', 'space')     # the keys arrive: a hotkey does switch
    report('A hotkey switches before the other combinations', int(wait(lambda: layout() == 'keyboard-ru')), 1)
    for keys in (('leftctrl', 'leftshift', 't'), ('leftctrl', 'leftshift', 'pause'), ('leftctrl', 'space'), ('leftshift',)):
        good, notes = 0, []
        for i in range(COUNT):
            before = ('keyboard-us', 'keyboard-ru')[i % 2]
            fcitx('SetCurrentIM', 's', before)
            wait(lambda: layout() == before)
            time.sleep(0.1)
            keyboard.chord(*keys)
            time.sleep(0.4)
            if layout() == before:
                good += 1
            else:
                notes.append(f'{i + 1}: {before} -> {layout()}')
        report(f'Other combinations do not switch ({"+".join(keys)})', good, notes=notes)
        keyboard.chord('esc')
    kate.close()


def number(keyboard):
    kate = Kate()
    good, notes = 0, []
    words = {'keyboard-us': 'Two hundred forty-seven dollars 23 cents', 'keyboard-ru': 'Двести сорок семь рублей 23 копейки'}
    for i in range(COUNT):
        before = ('keyboard-us', 'keyboard-ru')[i % 2]
        fcitx('SetCurrentIM', 's', before)
        wait(lambda: layout() == before)
        keyboard.chord('leftctrl', 'a')
        keyboard.chord('delete')
        time.sleep(0.3)
        keyboard.type('247-23')
        time.sleep(0.2)
        keyboard.chord('leftctrl', 'a')
        time.sleep(0.2)
        keyboard.chord('leftctrl', 'leftshift', 'pause')
        time.sleep(0.6)
        active, text = layout(), kate.text(keyboard)
        if text == words[before] and active == before:
            good += 1
        else:
            notes.append(f'{i + 1}: {text!r}, {before} -> {active}')
    report('Number to words works beside the hotkey', good, notes=notes)
    kate.close()


def state():
    problems = []
    kwin = [item[0] for item in (bus('call', 'org.kde.keyboard', '/Layouts', 'org.kde.KeyboardLayouts', 'getLayoutsList') or [[]])[0]]
    options = output('kreadconfig6', '--file', 'kxkbrc', '--group', 'Layout', '--key', 'Options')
    print(f'    KWin has {kwin}, options {options!r}')
    if kwin != ['us']:
        problems.append(f'KWin has {kwin}')
    if 'grp:' in options:
        problems.append(f'options {options}')
    config = pathlib.Path.home() / '.config/kglobalshortcutsrc'
    inside = False
    for line in config.read_text().splitlines() if config.exists() else ():
        if line.startswith('['):
            inside = line == f'[{KDE_SWITCHER}]'
        elif inside and '=' in line and not line.startswith('_k_friendly_name'):
            name, _, value = line.partition('=')
            keys, default = (value.split(',') + [''])[:2]
            print(f'    {line}')
            # the service itself is asked too: the file may be ahead of it
            live = bus('call', 'org.kde.kglobalaccel', '/kglobalaccel', 'org.kde.KGlobalAccel', 'shortcutKeys', 'as', '4',
                       KDE_SWITCHER, name, '', '') or [[]]
            keys_now = [key for key in live[0] if any(key[0])]
            if keys not in ('', 'none', default) or (keys == 'none' and keys_now):
                problems.append(f'{line}, the service has {keys_now}')
    report('KDE does not switch layouts', int(not problems), 1, problems)


def flags(keyboard):
    kate = Kate()
    good, notes = 0, []
    fcitx('SetCurrentIM', 's', 'keyboard-us')
    for name in NAMES:
        shown = wait(lambda: layout() == name and tray_icon() == NAMES[name])
        time.sleep(1.5)
        screenshot(f'flag-{name}')
        good += shown
        notes += [] if shown else [f'{layout()}, icon {tray_icon()}']
        keyboard.chord('leftmeta', 'space')
    report('Tray item names the flags (whether Plasma draws them: see the screenshots flag-*)', good, 2, notes)
    kate.close()


def punto():
    problems = []
    if not any(addon[0] == 'punto' and addon[5] for addon in (fcitx('GetAddonsV2') or [[]])[0]):
        problems.append('Fcitx5 has not loaded Punto')
    if not output('pgrep', '-u', str(os.getuid()), '-x', 'punto'):
        problems.append('the tray program does not run')
    tooltip = (tray_property('punto', 'ToolTip') or [None, None, ''])[2]
    print(f'    tray icon of Punto: {tooltip!r}')
    if not tooltip or 'off' in tooltip.lower():
        problems.append(f'its tray icon says {tooltip!r}')
    screenshot('punto')
    report('Punto is loaded and on', int(not problems), 1, problems)


def unsaved(keyboard):
    UNSAVED.write_text('')
    log = open('/tmp/kate.log', 'w')
    subprocess.Popen(['kate', '-n', str(UNSAVED)], stdout=log, stderr=log, start_new_session=True)
    wait(lambda: layout() != '', 25)
    time.sleep(2)
    fcitx('SetCurrentIM', 's', 'keyboard-us')
    time.sleep(0.5)
    keyboard.type('unsaved text')
    time.sleep(0.5)
    report('The text is not in the file yet', int(UNSAVED.read_text() == ''), 1)


def saved(keyboard):
    fcitx('SetCurrentIM', 's', 'keyboard-us')
    wait(lambda: layout() == 'keyboard-us')
    keyboard.type(' stays')
    time.sleep(0.3)
    keyboard.chord('leftctrl', 's')
    wait(lambda: UNSAVED.read_text() != '')
    text = UNSAVED.read_text().rstrip('\n')
    report('Unsaved text survives and goes on', int(text == 'unsaved text stays'), 1, [repr(text)])
    subprocess.run(['pkill', '-x', 'kate'])


def convert(keyboard):
    kate = Kate()
    good, notes = 0, []
    for i in range(COUNT):
        fcitx('SetCurrentIM', 's', 'keyboard-us')
        wait(lambda: layout() == 'keyboard-us')
        keyboard.chord('leftctrl', 'a')
        keyboard.chord('delete')
        time.sleep(0.3)
        keyboard.type('ghbdtn')
        time.sleep(0.2)
        keyboard.chord('pause')
        wait(lambda: layout() == 'keyboard-ru')
        time.sleep(0.4)
        if i == 0:
            screenshot('convert')
        active, text = layout(), kate.text(keyboard)
        if text == 'привет' and active == 'keyboard-ru':
            good += 1
        else:
            notes.append(f'{i + 1}: {text!r}, {active}')
    report('Punto converts after the setup', good, notes=notes)
    kate.close()


without_keyboard = {'session': session, 'state': state, 'punto': punto}
with_keyboard = {'flags': flags, 'hotkeys': hotkeys, 'others': others, 'convert': convert, 'number': number, 'unsaved': unsaved, 'saved': saved}
parts = sys.argv[1:]
if not parts or set(parts) - set(without_keyboard) - set(with_keyboard):
    sys.exit(__doc__)
keys = Keyboard() if set(parts) & set(with_keyboard) else None
for part in parts:
    if part in with_keyboard:
        with_keyboard[part](keys)
    else:
        without_keyboard[part]()
sys.exit(failures != 0)
