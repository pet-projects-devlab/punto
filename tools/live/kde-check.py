#!/usr/bin/python3
"""Runs in the Plasma session of the machine under test; started by kde-setup.sh.

kde-check.py part...
  session   one Fcitx5 process, started by KWin on Wayland, with the group keyboard-us, keyboard-ru
  hotkeys   10 times Control+Space and 10 times Super+Space in Kate: the layout, the flag in the tray, the name in the
            screen centre; a screenshot after the first ones
  convert   10 times ghbdtn and Pause in Kate, needs Punto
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
        for name in reversed(names):
            self.event(name, 0)

    def type(self, text):
        for c in text:
            self.chord('space' if c == ' ' else c)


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


def tray_icon():
    items = bus('get-property', 'org.kde.StatusNotifierWatcher', '/StatusNotifierWatcher', 'org.kde.StatusNotifierWatcher',
                'RegisteredStatusNotifierItems') or []
    for item in items:
        name, _, path = item.partition('/')
        prop = lambda key: bus('get-property', name, '/' + path, 'org.kde.StatusNotifierItem', key)
        if (prop('Id') or '').lower().startswith('fcitx'):
            return prop('IconName')
    return None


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
    report('Fcitx5 runs after login', int(not problems), 1, problems)


def hotkeys(keyboard):
    kate = Kate()
    # The popup is a method call to Plasma, seen by a monitor of the bus.
    monitor_log = pathlib.Path('/tmp/kde-check-osd.log')
    monitor = subprocess.Popen(['dbus-monitor', '--session', "interface='org.kde.osdService',member='kbdLayoutChanged'"],
                               stdout=open(monitor_log, 'w'), stderr=subprocess.DEVNULL)
    time.sleep(1)
    popups = lambda: [l.split('"')[1] for l in monitor_log.read_text().splitlines() if l.strip().startswith('string "') and 'string ":' not in l]
    for modifier, title in (('leftctrl', 'Control+Space'), ('leftmeta', 'Super+Space')):
        good, notes = 0, []
        fcitx('SetCurrentIM', 's', 'keyboard-us')
        time.sleep(1.5)
        for i in range(COUNT):
            before, shown = layout(), len(popups())
            keyboard.chord(modifier, 'space')
            other = 'keyboard-ru' if before == 'keyboard-us' else 'keyboard-us'
            switched = wait(lambda: layout() == other)
            icon = wait(lambda: tray_icon() == NAMES[other])
            popup = wait(lambda: len(popups()) > shown)
            if i < 2:
                time.sleep(0.2)
                screenshot(f'{title}-{other}')
            if switched and icon and popup:
                good += 1
            else:
                notes.append(f'{i + 1}: {before} -> {layout()}, icon {tray_icon()}, popup {popups()[shown:]}')
            time.sleep(0.6)
        report(f'Hotkeys switch the layout ({title})', good, notes=notes + [f'popup texts: {sorted(set(popups()))}'])
    left = kate.text(keyboard)
    report('Hotkeys type nothing', int(left == ''), 1, [repr(left)] if left else [])
    monitor.terminate()
    kate.close()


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


parts = sys.argv[1:]
if not parts or set(parts) - {'session', 'hotkeys', 'convert'}:
    sys.exit(__doc__)
keys = Keyboard() if set(parts) - {'session'} else None
for part in parts:
    if part == 'session':
        session()
    else:
        {'hotkeys': hotkeys, 'convert': convert}[part](keys)
sys.exit(failures != 0)
