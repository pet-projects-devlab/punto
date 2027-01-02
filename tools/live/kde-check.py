#!/usr/bin/python3
"""Runs in the Plasma session of the machine under test; started by kde-setup.sh.

kde-check.py part...
  session   one Fcitx5 process, started by KWin on Wayland, with the group keyboard-us, keyboard-ru; a Wayland session has no input
            method variables
  state     KDE does not switch layouts: KWin has only the layout us, no grp: option, every shortcut of the layout switcher is none; and the
            shortcut of the script is the only owner of both combinations
  flags     the tray item of Fcitx5 names the flag of both layouts, each with a screenshot flag-LAYOUT: only that one shows
            whether Plasma found the icon
  hotkeys   10 times each hotkey in Kate: exactly one switch, the flag in the tray, the name in the screen centre; a
            screenshot after the first ones
  others    10 times each combination that must not switch, half of them in each layout
  click     10 times a mouse click while Ctrl+Shift is held: no switch
  desktop   right after a login, before any text field: 10 times each hotkey with the focus on the desktop, then on the panel; each time one
            popup, on Wayland the flag too; the next text field has the new layout
  programs  10 times each hotkey in Kate, Konsole, Firefox, xterm and a full-screen xterm; what is not installed is named
  quick     two presses in quick succession, 10 times: two switches
  stopped   the hotkeys while Fcitx5 does not run: nothing starts it, no failed unit is left; then one press while it starts
  sides     10 times each of the eight combinations of left and right keys, released in both orders; on Wayland only the two left ones may
            switch, a right key held first is printed and not judged; in an X11 session all are only printed
  compose   10 times Right Alt, e and = give the euro sign in Kate: the keyboard option compose:ralt of the system acts
  right     typing and editing with the right Ctrl and Shift in Kate, Firefox and a GTK program
  rightpunto  Pause with Right Ctrl, Right Shift and both in Kate, needs Punto
  after     10 times one Ctrl+Shift after a conversion, and a word typed right after a global switch and converted, needs Punto
  convert   10 times ghbdtn and Pause in Kate, needs Punto
  number    10 times 247-23 selected and Ctrl+Shift+Pause in Kate, half of them in each layout, needs Punto
  punto     Fcitx5 has loaded Punto and the tray program runs and is on, with a screenshot
  unsaved   opens Kate, types a text and leaves it unsaved; the part "saved" of a later run continues it, saves and compares
The argument "taken" changes the parts state, desktop and programs: another KDE action has Ctrl+Shift, only Super+Space must switch.
Every repeated check prints "N of 10"; the exit code is non-zero when something failed.
"""
import http.server
import json
import os
import pathlib
import shutil
import subprocess
import sys
import threading
import time

from evdev import UInput, ecodes as e

COUNT = 10
SHOTS = pathlib.Path.home() / 'shots'
NAMES = {'keyboard-us': 'punto-flag-us', 'keyboard-ru': 'punto-flag-ru'}
KDE_SWITCHER = 'KDE Keyboard Layout Switcher'
VARIABLES = ('GTK_IM_MODULE', 'QT_IM_MODULE', 'XMODIFIERS', 'CLUTTER_IM_MODULE', 'SDL_IM_MODULE')
OPENSUSE_START = pathlib.Path('/usr/etc/xdg/plasma-workspace/env/20-fcitx5-plasma-setup.sh')    # of its package of Fcitx5; only for X11 programs
UNSAVED = pathlib.Path.home() / 'punto-unsaved.txt'
SHORTCUT = 'fcitx5-switch-layout.desktop'
CODES = {'Ctrl+Shift': (0x05000020, 0x06000000), 'Meta+Space': (0x10000020,)}
CTRL_SHIFT, SHIFT_CTRL, SUPER_SPACE = ('leftctrl', 'leftshift'), ('leftshift', 'leftctrl'), ('leftmeta', 'space')
WAYLAND = os.environ.get('XDG_SESSION_TYPE') == 'wayland'
failures = 0
taken = False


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


def active():
    """1 for the first layout, 2 for the second, also where no text field has the focus."""
    answer = fcitx('State')
    return answer[0] if answer else 0


def set_layout(name):
    fcitx('SetCurrentIM', 's', name)
    wait(lambda: layout() == name)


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

    def press(self, keys, first_up_first=False, count=1):
        """A hotkey: the keys go down in this order; they go up in the opposite order or, when asked, in the same one."""
        for _ in range(count):
            for name in keys:
                self.event(name, 1)
            time.sleep(0.04)
            for name in keys if first_up_first else reversed(keys):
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
        for name in VARIABLES:
            if name == 'XMODIFIERS' and OPENSUSE_START.exists():
                print(f'    openSUSE itself sets {name}={os.environ.get(name)}')
            elif os.environ.get(name):
                problems.append(f'{name}={os.environ[name]} is set')
    report('Fcitx5 runs after login', int(not problems), 1, problems)


def popup_monitor():
    log = pathlib.Path('/tmp/kde-check-osd.log')
    monitor = subprocess.Popen(['dbus-monitor', '--session', "interface='org.kde.osdService',member='kbdLayoutChanged'"],
                               stdout=open(log, 'w'), stderr=subprocess.DEVNULL)
    time.sleep(1)
    return monitor, lambda: [l.split('"')[1] for l in log.read_text().splitlines() if l.strip().startswith('string "') and 'string ":' not in l]


def hotkeys(keyboard):
    kate = Kate()
    # The popup is a method call to Plasma, seen by a monitor of the bus.
    monitor, popups = popup_monitor()
    for keys, title in ((CTRL_SHIFT, 'Left Ctrl+Left Shift'), (SHIFT_CTRL, 'Left Shift+Left Ctrl'), (SUPER_SPACE, 'Super+Space')):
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
    for keys in (('leftctrl', 'leftshift', 't'), ('leftctrl', 'leftshift', 'right'), ('leftctrl', 'leftshift', 'pause'), ('leftctrl', 'leftshift', 'esc'),
                 ('leftctrl', 'space'), ('leftshift',), ('leftctrl',)):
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
        if keys[-1] == 'esc':       # KDE opened its system monitor
            subprocess.run(['pkill', '-f', 'plasma-systemmonitor'])
            time.sleep(1.5)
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
            keys = value.split(',')[0]
            print(f'    {line}')
            # the service itself is asked too: the file may be ahead of it
            live = bus('call', 'org.kde.kglobalaccel', '/kglobalaccel', 'org.kde.KGlobalAccel', 'shortcutKeys', 'as', '4',
                       KDE_SWITCHER, name, '', '') or [[]]
            keys_now = [key for key in live[0] if any(key[0])]
            if keys not in ('', 'none') or keys_now:
                problems.append(f'{line}, the service has {keys_now}')
    report('KDE does not switch layouts', int(not problems), 1, problems)
    problems = []
    for name, codes in CODES.items():
        owners = {item[2] for code in codes for item in
                  (bus('call', 'org.kde.kglobalaccel', '/kglobalaccel', 'org.kde.KGlobalAccel', 'globalShortcutsByKey', '(ai)(i)',
                       '4', str(code), '0', '0', '0', '0') or [[]])[0]}
        print(f'    {name} belongs to {sorted(owners)}')
        if owners != ({'kwin'} if taken and name == 'Ctrl+Shift' else {SHORTCUT}):
            problems.append(f'{name} belongs to {sorted(owners)}')
    own = str(((fcitx('GetConfig', 's', 'fcitx://config/global') or [{}])[0].get('data') or {}).get('Hotkey', ''))
    if 'Control+Shift' in own or 'Shift+Control' in own or 'Super+space' in own:
        problems.append('Fcitx5 has the hotkeys too')
    report('The hotkeys have one owner', int(not problems), 1, problems)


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


def count_switches(keyboard, name, keys, extra=lambda before: '', note=None, **how):
    """10 presses, each has to change the state exactly once."""
    good, notes = 0, []
    for i in range(COUNT):
        before = active()
        keyboard.press(keys, **how)
        wait(lambda: active() != before, 1)
        time.sleep(0.4)     # a second switcher would switch back
        problem = extra(before) if active() == 3 - before else f'{before} -> {active()}'
        good += not problem
        notes += [f'{i + 1}: {problem}'] if problem else []
    report(name, good, notes=notes + ([note] if note else []))


def good_hotkeys():
    return ((SUPER_SPACE, 'Super+Space'),) if taken else ((CTRL_SHIFT, 'Left Ctrl+Left Shift'), (SHIFT_CTRL, 'Left Shift+Left Ctrl'), (SUPER_SPACE, 'Super+Space'))


def taken_keys(keyboard, where):
    """Ctrl+Shift belongs to another action, here the overview of KWin; Esc closes it."""
    good, notes = 0, []
    for _ in range(COUNT):
        before = active()
        keyboard.press(CTRL_SHIFT)
        time.sleep(0.8)
        effects = bus('get-property', 'org.kde.KWin', '/Effects', 'org.kde.kwin.Effects', 'activeEffects') or []
        keyboard.chord('esc')
        time.sleep(0.5)
        if active() == before and 'overview' in effects:
            good += 1
        else:
            notes.append(f'{before} -> {active()}, effects {effects}')
    report(f'Ctrl+Shift stays with its action ({where})', good, COUNT, notes)


def desktop(keyboard):
    subprocess.run(['pkill', '-x', 'kate'])
    time.sleep(1)
    monitor, popups = popup_monitor()
    shown = [0]

    def popup_and_flag(before):
        wait(lambda: len(popups()) > shown[0], 1)
        new, shown[0] = len(popups()) - shown[0], len(popups())
        icon = tray_icon() if WAYLAND else None
        if new != 1:
            return f'{new} popups'
        return f'flag {icon}' if WAYLAND and icon != tuple(NAMES.values())[active() - 1] else ''

    for focus in 'desktop', 'panel':
        if focus == 'panel':
            # Meta+Alt+P moves the focus between the panels
            keyboard.chord('leftmeta', 'leftalt', 'p')
            time.sleep(1)
        for keys, title in good_hotkeys():
            count_switches(keyboard, f'Hotkeys switch without a text field ({title}, focus on the {focus})', keys, popup_and_flag)
        if taken and focus == 'desktop':
            taken_keys(keyboard, focus)
    keyboard.chord('esc')
    monitor.terminate()
    good, notes = 0, []
    for _ in range(4):
        keyboard.press(SUPER_SPACE if taken else CTRL_SHIFT)
        time.sleep(0.5)
        want = tuple(NAMES)[active() - 1]
        kate = Kate()
        keyboard.type('f')
        text = kate.text(keyboard)
        if layout() == want and text == ('f' if want == 'keyboard-us' else 'а'):
            good += 1
        else:
            notes.append(f'{want}: Kate has {layout()}, {text!r}')
        kate.close()
        time.sleep(1)
    report('The next text field has the new layout', good, 4, notes)


def programs(keyboard):
    for name, command, seconds in (('Kate', None, 0), ('Konsole', ['konsole'], 4), ('Firefox', ['firefox', '--new-window', 'about:blank'], 12),
                                   ('xterm', ['xterm'], 3), ('full-screen xterm', ['xterm', '-fullscreen'], 3)):
        if command and not shutil.which(command[0]):
            print(f'    {name} is not installed')
            continue
        kate = None if command else Kate()
        process = command and subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        time.sleep(seconds)
        for keys, title in good_hotkeys():
            count_switches(keyboard, f'Hotkeys switch in every kind of program ({name}, {title})', keys)
        if taken and kate:
            taken_keys(keyboard, name)
        if kate:
            kate.close()
        else:
            os.killpg(process.pid, 15)
            process.wait()
        time.sleep(1)


def click(keyboard):
    pointer = UInput({e.EV_KEY: [e.BTN_LEFT], e.EV_REL: [e.REL_X, e.REL_Y]}, name='punto-live-pointer')
    time.sleep(1.5)
    kate = Kate()
    good, notes = 0, []
    for i in range(COUNT):
        before = ('keyboard-us', 'keyboard-ru')[i % 2]
        set_layout(before)
        time.sleep(0.1)
        for name in CTRL_SHIFT:
            keyboard.event(name, 1)
        for value in 1, 0:
            pointer.write(e.EV_KEY, e.BTN_LEFT, value)
            pointer.syn()
            time.sleep(0.05)
        for name in SHIFT_CTRL:
            keyboard.event(name, 0)
        time.sleep(0.5)
        if layout() == before:
            good += 1
        else:
            notes.append(f'{i + 1}: {before} -> {layout()}')
    report('Other combinations do not switch (mouse click with Ctrl+Shift held)', good, notes=notes)
    kate.close()
    pointer.close()


def quick(keyboard):
    kate = Kate()
    monitor = subprocess.Popen(['dbus-monitor', '--session', "interface='org.fcitx.Fcitx.Controller1',member='Toggle'"],
                               stdout=open('/tmp/kde-check-toggle.log', 'w'), stderr=subprocess.DEVNULL)
    time.sleep(1)
    calls = lambda: pathlib.Path('/tmp/kde-check-toggle.log').read_text().count('member=Toggle')
    good, notes = 0, []
    for i in range(COUNT):
        before, old = active(), calls()
        keyboard.press(CTRL_SHIFT, count=2)
        time.sleep(0.8)
        if active() == before and calls() == old + 2:
            good += 1
        else:
            notes.append(f'{i + 1}: {before} -> {active()}, {calls() - old} calls')
    report('Two quick presses switch twice', good, notes=notes)
    monitor.terminate()
    kate.close()


def stopped(keyboard):
    entry = output('kreadconfig6', '--file', 'kwinrc', '--group', 'Wayland', '--key', 'InputMethod')

    def select(value):
        subprocess.run(['kwriteconfig6', '--notify', '--file', 'kwinrc', '--group', 'Wayland', '--key', 'InputMethod', value])
        # kwriteconfig6 sometimes ends before its notification is sent, so once more, as the script does it
        output('busctl', '--user', 'emit', '/kwinrc', 'org.kde.kconfig.notify', 'ConfigChanged', 'a{saay}', '1', 'Wayland', '1', '11', *map(str, b'InputMethod'))

    running = lambda: output('pgrep', '-u', str(os.getuid()), '-x', 'fcitx5')
    if WAYLAND:
        select('')
    else:
        subprocess.run(['pkill', '-x', 'fcitx5'])
    wait(lambda: not running(), 10)
    problems = [] if not running() else ['Fcitx5 did not stop']
    for keys in (CTRL_SHIFT, SUPER_SPACE) * 3:
        keyboard.press(keys)
        time.sleep(0.5)
    time.sleep(1)
    if running():
        problems.append('a press started Fcitx5')
    failed = output('systemctl', '--user', '--failed', '--no-legend', '--plain')
    if failed:
        problems.append(f'failed units: {failed}')
    report('Hotkey does not start Fcitx5', int(not problems), 1, problems)
    if not WAYLAND:
        subprocess.Popen(['fcitx5', '-d'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return
    select(entry)
    wait(running, 10)
    keyboard.press(CTRL_SHIFT)
    wait(lambda: active() != 0, 10)
    time.sleep(2)
    parent = output('ps', '-o', 'comm=', '-p', output('ps', '-o', 'ppid=', '-p', running().split()[0]).strip())
    report('A press while Fcitx5 starts does no harm', int(parent == 'kwin_wayland' and len(running().split()) == 1), 1, [f'parent {parent}, state {active()}'])
    kate = Kate()
    count_switches(keyboard, 'The hotkeys count right after that', CTRL_SHIFT)
    kate.close()


def sides(keyboard):
    subprocess.run(['pkill', '-x', 'kate'])
    time.sleep(0.7)
    for first, second in (('left', 'left'), ('right', 'right'), ('left', 'right'), ('right', 'left')):
        for one, two in (('ctrl', 'shift'), ('shift', 'ctrl')):
            for up in False, True:
                keys, switched = (first + one, second + two), 0
                for _ in range(COUNT):
                    before = active()
                    keyboard.press(keys, first_up_first=up)
                    time.sleep(0.4)
                    switched += active() != before
                title = f'{"+".join(keys)}, {"first" if up else "second"} key released first'
                if not WAYLAND or (first, second) == ('right', 'left'):
                    print(f'    {title}: switched {switched} of {COUNT}', flush=True)
                else:
                    left = first == second == 'left'
                    report(f'{"Left keys switch" if left else "Right key pressed second does not switch"} ({title})', switched if left else COUNT - switched)


PAGE = b"""<textarea id=t autofocus style="width:90vw;height:80vh"></textarea><script>
setInterval(()=>fetch('/',{method:'POST',body:t.value}),100);setInterval(()=>t.focus(),300)</script>"""


def right(keyboard):
    """The same work in each program: capitals, Russian letters, and cutting and pasting a selection, all with the right keys."""
    web = ['']

    class Page(http.server.BaseHTTPRequestHandler):
        def log_message(self, *arguments):
            pass

        def do_GET(self):
            self.send_response(200)
            self.send_header('Content-Type', 'text/html')
            self.end_headers()
            self.wfile.write(PAGE)

        def do_POST(self):
            web[0] = self.rfile.read(int(self.headers['Content-Length'])).decode()
            self.send_response(204)
            self.end_headers()

    server = http.server.ThreadingHTTPServer(('127.0.0.1', 8123), Page)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    file = pathlib.Path.home() / 'punto-right.txt'
    gtk = next((name for name in ('mousepad', 'gnome-text-editor', 'gedit') if shutil.which(name)), None)
    for name, command, seconds in (('Kate', ['kate', '-n', str(file)], 5), ('Firefox', ['firefox', '--new-window', 'http://127.0.0.1:8123/'], 12),
                                   (gtk, [gtk, str(file)], 5)):
        if not name or not shutil.which(command[0]):
            print(f'    {name or "A GTK program"} is not installed')
            continue
        file.write_text('')
        process = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        time.sleep(seconds)

        def text():
            if name == 'Firefox':
                time.sleep(0.4)
                return web[0]
            keyboard.chord('leftctrl', 's')
            time.sleep(0.5)
            return file.read_text().rstrip('\n')

        def clear():
            keyboard.chord('leftctrl', 'a')
            keyboard.chord('delete')
            time.sleep(0.2)

        good, total, notes = 0, 0, []

        def compare(what, want):
            nonlocal good, total
            total += 1
            got = text()
            good += got == want
            notes.extend([] if got == want else [f'{what}: {got!r}, not {want!r}'])

        set_layout('keyboard-us')
        clear()
        keyboard.type('ab')
        keyboard.chord('rightshift', 'c')
        keyboard.chord('rightshift', '1')
        compare('capitals', 'abC!')
        clear()
        set_layout('keyboard-ru')
        keyboard.chord('rightshift', 'f')
        keyboard.chord('rightshift', '8')
        compare('Russian capitals', 'А*')
        for one, two in (('rightctrl', 'rightshift'), ('rightshift', 'rightctrl'), ('leftctrl', 'rightshift'), ('leftshift', 'rightctrl'),
                         ('rightctrl', 'leftshift'), ('rightshift', 'leftctrl')):
            set_layout('keyboard-us')
            clear()
            keyboard.type('ab')
            keyboard.chord(one, two, 'left')
            time.sleep(0.1)
            keyboard.chord('rightctrl', 'x')
            time.sleep(0.2)
            keyboard.type('1')
            for _ in range(2):
                keyboard.chord('rightctrl', 'v')
                time.sleep(0.2)
            compare(f'{one}+{two}+Left, cut and paste', '1abab')
        report(f'Right-hand keys keep working ({name})', good, total, notes)
        os.killpg(process.pid, 15)
        process.wait()
        time.sleep(1)
    server.shutdown()


def compose(keyboard):
    kate = Kate()
    set_layout('keyboard-us')
    good = 0
    for _ in range(COUNT):
        keyboard.chord('leftctrl', 'a')
        keyboard.chord('delete')
        for key in 'rightalt', 'e', 'equal':
            keyboard.chord(key)
        good += kate.text(keyboard) == '€'
    report('Harmless system options keep working', good)
    kate.close()


def rightpunto(keyboard):
    kate = Kate()

    def work(text, select, keys):
        set_layout('keyboard-us')
        keyboard.chord('leftctrl', 'a')
        keyboard.chord('delete')
        time.sleep(0.2)
        keyboard.type(text)
        time.sleep(0.2)
        if select:
            keyboard.chord('leftctrl', 'a')
            time.sleep(0.2)
        keyboard.chord(*keys, 'pause')
        time.sleep(0.7)
        return kate.text(keyboard)

    for side_keys in (('rightshift',), ('rightctrl',), ('rightctrl', 'rightshift'), ('rightctrl', 'leftshift'), ('leftctrl', 'rightshift')):
        left = tuple(name.replace('right', 'left') for name in side_keys)
        text = '24' if len(side_keys) == 2 else 'ghbdtn'
        want, got = work(text, True, left), [work(text, True, side_keys) for _ in range(COUNT)]
        good = sum(result == want != text for result in got)
        report(f'Right-hand keys keep working (Punto, {"+".join(side_keys)}+Pause)', good, notes=[f'{want!r}, {sorted(set(got))}'])
    kate.close()


def after(keyboard):
    kate = Kate()
    clear = lambda: (keyboard.chord('leftctrl', 'a'), keyboard.chord('delete'), time.sleep(0.3))
    good, notes = 0, []
    for i in range(COUNT):
        set_layout('keyboard-us')
        clear()
        keyboard.type('ghbdtn')
        time.sleep(0.2)
        keyboard.chord('pause')
        wait(lambda: layout() == 'keyboard-ru')
        time.sleep(0.5)
        keyboard.press(CTRL_SHIFT)
        wait(lambda: layout() == 'keyboard-us')
        time.sleep(0.4)
        if layout() == 'keyboard-us' and kate.text(keyboard) == 'привет':
            good += 1
        else:
            notes.append(f'{i + 1}: {layout()}, {kate.text(keyboard)!r}')
    report('Hotkey works after Punto switched the layout', good, notes=notes)
    good, notes = 0, []
    for i in range(COUNT):
        set_layout('keyboard-ru')
        clear()
        keyboard.press(CTRL_SHIFT)
        time.sleep(0.1)
        keyboard.type('ghbdtn')
        time.sleep(0.2)
        keyboard.chord('pause')
        wait(lambda: layout() == 'keyboard-ru')
        time.sleep(0.5)
        if layout() == 'keyboard-ru' and kate.text(keyboard) == 'привет':
            good += 1
        else:
            notes.append(f'{i + 1}: {layout()}, {kate.text(keyboard)!r}')
    report('Word after a global switch converts', good, notes=notes)
    kate.close()


without_keyboard = {'session': session, 'state': state, 'punto': punto}
with_keyboard = {'flags': flags, 'hotkeys': hotkeys, 'others': others, 'convert': convert, 'number': number, 'unsaved': unsaved, 'saved': saved,
                 'click': click, 'desktop': desktop, 'programs': programs, 'quick': quick, 'stopped': stopped, 'sides': sides, 'right': right, 'compose': compose,
                 'rightpunto': rightpunto, 'after': after}
taken = 'taken' in sys.argv[1:]
parts = [part for part in sys.argv[1:] if part != 'taken']
if not parts or set(parts) - set(without_keyboard) - set(with_keyboard):
    sys.exit(__doc__)
keys = Keyboard() if set(parts) & set(with_keyboard) else None
for part in parts:
    if part in with_keyboard:
        with_keyboard[part](keys)
    else:
        without_keyboard[part]()
sys.exit(failures != 0)
