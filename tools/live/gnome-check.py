#!/usr/bin/python3
"""Runs in the GNOME session of the machine under test; started by gnome.sh.

gnome-check.py [part...]
  first      one word in GNOME Text Editor
  editor firefox terminal writer xwayland
             10 words, each with one Pause, so the layout changes with each of them; then a word restored by
             a second Pause and two letters right after Pause
  editor-stopped firefox-stopped terminal-stopped
             the 10 words with the application stopped for 150 ms at the moment of Pause
  editor-restore firefox-restore terminal-restore xwayland-restore
             10 words restored, with the layout, by a second Pause
  editor-typing firefox-typing terminal-typing xwayland-typing
             10 times a word, Pause and more text without a gap: the layout this text came out in
  switch     Alt+Tab right after Pause with the editor idle and stopped, and back
  password   a password field in Firefox
  long       a word behind 4500 characters
  revive     5 times: the engine is killed and Pause works again 4 s later; takes 3 minutes, because the
             extension starts a dead engine at most once in 30 s
  program    the names of the focused programs that the engine gets
  menu       the switch in the menu of the indicator
  lock       lock screen and back
  bare       only for gnome.sh bare
Without parts: all except first and bare.
"""
import http.server
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import threading
import time

from evdev import AbsInfo, UInput, ecodes as e

HOME = pathlib.Path.home()
WORDS = 10
WORD, CONVERTED = 'ghbdtn', 'привет'
EXTENSION = 'punto@devlab.by'
failures = 0


class Keyboard:
    """One device for the whole run: the compositor needs a moment to pick up a new one."""

    def __init__(self):
        self.device = UInput({e.EV_KEY: range(1, 249)}, name='punto-live-check')
        time.sleep(1)

    def event(self, name, value):
        self.device.write(e.EV_KEY, e.ecodes['KEY_' + name.upper()], value)
        self.device.syn()
        time.sleep(0.012)

    def chord(self, *names):
        for name in names:
            self.event(name, 1)
        for name in reversed(names):
            self.event(name, 0)

    def type(self, text):
        for c in text:
            if c.isupper():
                self.chord('leftshift', c)
            else:
                self.chord('space' if c == ' ' else c)


class Pointer:
    """Clicks into the middle of an element of the Shell that is found by its accessible name."""
    RANGE = 32767

    def __init__(self):
        axis = AbsInfo(0, 0, self.RANGE, 0, 0, 0)
        self.device = UInput({e.EV_KEY: [e.BTN_LEFT], e.EV_ABS: [(e.ABS_X, axis), (e.ABS_Y, axis)]},
                             name='punto-live-pointer')
        time.sleep(1)

    def click(self, name):
        import gi
        gi.require_version('Atspi', '2.0')
        from gi.repository import Atspi
        desktop = Atspi.get_desktop(0)
        shells = [desktop.get_child_at_index(i) for i in range(desktop.get_child_count())]
        found, size = None, None

        def walk(node):
            nonlocal found, size
            if node is None:
                return
            box = node.get_extents(Atspi.CoordType.SCREEN) if node.get_component_iface() else None
            if box and size is None and box.width > 600:
                size = (box.width, box.height)
            if not found and node.get_name() == name and box and box.width > 0 \
                    and node.get_state_set().contains(Atspi.StateType.SHOWING):
                found = box
            for i in range(node.get_child_count()):
                walk(node.get_child_at_index(i))

        for shell in shells:
            if shell is not None and shell.get_name() == 'gnome-shell':
                walk(shell)
        if not found or not size:
            sys.exit(f'{name!r} is not on the screen')
        self.device.write(e.EV_ABS, e.ABS_X, round((found.x + found.width / 2) * self.RANGE / size[0]))
        self.device.write(e.EV_ABS, e.ABS_Y, round((found.y + found.height / 2) * self.RANGE / size[1]))
        self.device.syn()
        time.sleep(0.3)
        for value in (1, 0):
            self.device.write(e.EV_KEY, e.BTN_LEFT, value)
            self.device.syn()
            time.sleep(0.05)
        time.sleep(0.7)


def output(*command):
    return subprocess.run(command, capture_output=True, text=True).stdout.strip()


def layout():
    """Name of the current input source: the Shell saves the ones chosen last."""
    sources = re.findall(r"\('\w+', '([^']+)'\)",
                         output('gsettings', 'get', 'org.gnome.desktop.input-sources', 'mru-sources'))
    return sources[0] if sources else 'punto-us'


def set_layout(name):
    for _ in range(4):
        if layout() == name:
            return
        keyboard.chord('leftmeta', 'space')
        time.sleep(0.5)
    sys.exit(f'the layout stays {layout()}')


class App:
    """A started application with one text field that has the focus."""
    process_name = ''

    def __init__(self, text=''):
        set_layout('punto-us')
        self.start(text)

    def start(self, text):
        raise NotImplementedError

    def text(self):
        raise NotImplementedError

    def run(self, *command, **environment):
        self.process = subprocess.Popen(command, env={**os.environ, **environment}, start_new_session=True,
                                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def signal(self, number):
        subprocess.run(['pkill', f'-{int(number)}', '-f', self.process_name], check=False)

    def close(self):
        self.signal(signal.SIGCONT)
        self.signal(signal.SIGKILL)
        time.sleep(1)


class Editor(App):
    process_name = '^/usr/bin/gnome-text-editor|^gnome-text-editor'

    def start(self, text):
        self.file = pathlib.Path('/tmp/punto-editor.txt')
        self.file.write_text(text)
        # Text that was not saved comes back otherwise.
        shutil.rmtree(HOME / '.local/share/org.gnome.TextEditor', ignore_errors=True)
        subprocess.run(['gsettings', 'set', 'org.gnome.TextEditor', 'restore-session', 'false'], check=True)
        self.run('gnome-text-editor', str(self.file))
        time.sleep(3)

    def text(self):
        # Now and then the editor ignores the first Ctrl+S; said aloud, so that a lost key cannot hide here.
        before = self.file.stat().st_mtime_ns
        for attempt in range(3):
            if attempt:
                print('NOTE  Ctrl+S again: the editor has not saved', flush=True)
            keyboard.chord('leftctrl', 's')
            for _ in range(14):
                time.sleep(0.05)
                if self.file.stat().st_mtime_ns != before:
                    time.sleep(0.1)
                    return self.file.read_text().rstrip('\n')
        return self.file.read_text().rstrip('\n')


class Terminal(App):
    process_name = 'gnome-terminal-server'

    def start(self, text):
        self.file = pathlib.Path('/tmp/punto-terminal.txt')
        self.file.write_text('')
        self.run('gnome-terminal', '--', 'sh', '-c', f'cat > {self.file}')
        time.sleep(3)

    def text(self):
        keyboard.chord('enter')
        time.sleep(0.3)
        return self.file.read_text().rstrip('\n')


class Writer(App):
    process_name = 'soffice'

    def start(self, text):
        self.file = pathlib.Path('/tmp/punto-writer.fodt')
        source = self.file.with_suffix('.txt')
        source.write_text('')
        self.file.unlink(missing_ok=True)
        subprocess.run(['soffice', '--headless', '--convert-to', 'fodt:OpenDocument Text Flat XML', '--outdir',
                        '/tmp', str(source)], check=True, capture_output=True)
        self.run('soffice', '--writer', '--norestore', '--nologo', str(self.file))
        time.sleep(9)
        keyboard.chord('esc')
        keyboard.type('x ')  # LibreOffice makes the first letter of a sentence a capital one

    def text(self):
        keyboard.chord('leftctrl', 's')
        time.sleep(2)
        body = re.search(r'<office:text.*?</office:text>', self.file.read_text(), re.S).group()
        paragraphs = re.findall(r'<text:p.*?(?:/>|</text:p>)', body, re.S)
        return re.sub(r'<.*?>', '', ''.join(paragraphs).replace('<text:s/>', ' '))[2:]


class Gtk3(App):
    """A GTK3 text field under XWayland, connected to IBus by itself."""
    process_name = 'punto-gtk3.py'

    def start(self, text):
        self.file = pathlib.Path('/tmp/punto-gtk3.txt')
        self.file.write_text('')
        script = pathlib.Path('/tmp/punto-gtk3.py')
        script.write_text(f'''
import gi
gi.require_version('Gtk', '3.0')
from gi.repository import Gtk
window, view = Gtk.Window(title='punto'), Gtk.TextView()
view.get_buffer().connect('changed', lambda b: open('{self.file}', 'w').write(b.get_property('text')))
window.add(view); window.set_default_size(500, 300); window.show_all(); view.grab_focus(); Gtk.main()
''')
        self.run('python3', str(script), GDK_BACKEND='x11', GTK_IM_MODULE='ibus')
        time.sleep(3)

    def text(self):
        return self.file.read_text()


class Firefox(App):
    process_name = '/snap/firefox/.*/firefox'
    field = '<textarea id=f rows=10 cols=80 autofocus></textarea>'
    value = ''

    def start(self, text):
        profile = HOME / 'snap/firefox/common/punto-check'
        profile.mkdir(parents=True, exist_ok=True)
        (profile / 'user.js').write_text(''.join(f'user_pref("{name}", {value});\n' for name, value in {
            'browser.aboutwelcome.enabled': 'false',
            'browser.shell.checkDefaultBrowser': 'false',
            'browser.startup.homepage_override.mstone': '"ignore"',
            'browser.sessionstore.resume_from_crash': 'false',
            'datareporting.policy.dataSubmissionEnabled': 'false',
            'termsofuse.bypassNotification': 'true',
            'signon.rememberSignons': 'false',
        }.items()))
        app = self

        class Page(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                self.send_response(200)
                self.send_header('Content-Type', 'text/html; charset=utf-8')
                self.end_headers()
                self.wfile.write(f'''<!doctype html>{app.field}<script>
f.oninput = () => fetch('/', {{method: 'POST', body: f.value}})</script>'''.encode())

            def do_POST(self):
                app.value = self.rfile.read(int(self.headers['Content-Length'])).decode()
                self.send_response(204)
                self.end_headers()

            def log_message(self, *_):
                pass

        self.server = http.server.HTTPServer(('127.0.0.1', 0), Page)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.run('firefox', '--profile', str(profile), '--new-instance',
                 f'http://127.0.0.1:{self.server.server_port}/')
        time.sleep(9)

    def text(self):
        time.sleep(0.5)
        return self.value

    def close(self):
        super().close()
        self.server.shutdown()


class FirefoxPassword(Firefox):
    field = '<input autofocus><input id=f type=password>'

    def start(self, text):
        super().start(text)
        # Firefox does not tell IBus that a field focused while the page loads is one for passwords.
        keyboard.chord('tab')
        time.sleep(0.5)


def report(name, passed, details=''):
    global failures
    failures += not passed
    print(f'{"PASS" if passed else "FAIL"}  {name}{"  " + details if details else ""}', flush=True)


def expect(name, actual, expected):
    report(name, actual == expected, '' if actual == expected else f'got {actual!r}, expected {expected!r}')


def words(name, app_class, stopped=False):
    app = app_class()
    for _ in range(WORDS):
        keyboard.type(WORD)
        time.sleep(0.25)
        if stopped:
            app.signal(signal.SIGSTOP)
            keyboard.chord('pause')
            time.sleep(0.15)
            app.signal(signal.SIGCONT)
        else:
            keyboard.chord('pause')
        time.sleep(0.6)
        keyboard.type(' ')
    received = app.text().split()
    # Each Pause switches the layout, so the next word is typed in the other one.
    right = sum(actual == expected for actual, expected in zip(received, [CONVERTED, WORD] * (WORDS // 2)))
    passed = right == WORDS == len(received)
    report(f'{name}, {"stopped for 150 ms" if stopped else "idle"}: {right} of {WORDS} words', passed,
           '' if passed else repr(received))
    app.close()


def field(name, app_class):
    words(name, app_class)
    app = app_class()
    keyboard.type('ab ' + WORD)
    time.sleep(0.25)
    keyboard.chord('pause')
    time.sleep(0.6)
    keyboard.chord('pause')
    time.sleep(0.6)
    keyboard.type(' ' + WORD)
    keyboard.chord('pause')
    keyboard.type('Xy')  # follows without a gap; either layout is right, a lost key is not
    time.sleep(0.6)
    text = app.text()
    report(f'{name}: Pause twice, then Shift+x and y right after Pause',
           re.fullmatch(f'ab {WORD} {CONVERTED}[XЧ][yн]', text) is not None, repr(text))
    app.close()


def restore(name, app_class):
    app = app_class()
    layouts = []
    for _ in range(WORDS):
        keyboard.type(WORD)
        time.sleep(0.25)
        for _ in range(2):
            keyboard.chord('pause')
            time.sleep(0.6)
            layouts.append(layout())
        keyboard.type(' ')
    received = app.text().split()
    right = sum(word == WORD and layouts[2 * i:2 * i + 2] == ['punto-ru', 'punto-us']
                for i, word in enumerate(received[:WORDS]))
    passed = right == WORDS == len(received)
    report(f'{name}: {right} of {WORDS} words and layouts restored', passed,
           '' if passed else f'{received!r} {layouts!r}')
    app.close()


def typing(name, app_class, required=0):
    app = app_class()
    for _ in range(WORDS):
        set_layout('punto-us')
        keyboard.type(WORD)
        keyboard.chord('pause')
        keyboard.type(' vbh')
        time.sleep(0.8)
        keyboard.type(' ')
    text = app.text()
    received = text.split()
    pairs = list(zip(received[::2], received[1::2]))
    whole = sum(word == CONVERTED and re.fullmatch('[vм][bи][hр]', rest) is not None for word, rest in pairs)
    counts = {'new layout': sum(rest == 'мир' for _, rest in pairs), 'old': sum(rest == 'vbh' for _, rest in pairs)}
    counts['mixed'] = whole - sum(counts.values())
    report(f'{name}: text right after Pause, nothing lost {whole} of {WORDS}; '
           + ', '.join(f'{what} {count}' for what, count in counts.items()),
           whole == WORDS == len(pairs) and counts['new layout'] >= required, repr(text))
    app.close()


def switch_window():
    for stopped in (False, True):
        editor = Editor('ab  cd')
        keyboard.chord('leftctrl', 'home')
        for _ in range(3):
            keyboard.chord('right')
        other = Terminal()
        keyboard.chord('leftalt', 'tab')
        time.sleep(1)
        keyboard.type(WORD)
        time.sleep(0.3)
        if stopped:
            editor.signal(signal.SIGSTOP)
        keyboard.chord('pause')
        keyboard.chord('leftalt', 'tab')
        if stopped:
            time.sleep(0.2)
            editor.signal(signal.SIGCONT)
        time.sleep(1)
        name = f'Alt+Tab right after Pause, editor {"stopped for 200 ms" if stopped else "idle"}'
        expect(f'{name}: the other window stays empty', other.text(), '')
        keyboard.chord('leftalt', 'tab')
        time.sleep(1)
        expect(f'{name}: the word after coming back', editor.text(), f'ab {CONVERTED} cd')
        other.close()
        editor.close()


def one_word():
    """Types a word into the focused editor with punto-us and converts it."""
    set_layout('punto-us')
    keyboard.type(WORD)
    time.sleep(0.3)
    keyboard.chord('pause')
    time.sleep(0.6)
    return layout()


def revive():
    app = Editor()
    right = 0
    details = []
    for trial in range(5):
        if trial:
            time.sleep(27)
        set_layout('punto-us')
        subprocess.run(['pkill', '-f', 'ibus-engine-punto'], check=False)
        time.sleep(4)
        current = one_word()
        text = app.text()
        right += text == CONVERTED and current == 'punto-ru'
        details.append((text, current))
        keyboard.chord('leftctrl', 'a')
        keyboard.chord('backspace')
    report(f'Pause after the engine died: {right} of 5', right == 5, '' if right == 5 else repr(details))
    app.close()


def program():
    """The names the extension sends to the engine while the focus moves."""
    log = pathlib.Path('/tmp/punto-program.log')
    with log.open('w') as file:
        monitor = subprocess.Popen(['dbus-monitor', '--session', "interface='org.punto.IBus1',member='SetProgram'"],
                                   stdout=file, stderr=subprocess.DEVNULL)
    time.sleep(1)
    for app_class in (Editor, Firefox, Gtk3):
        app = app_class()
        app.close()
    time.sleep(1)
    monitor.terminate()
    monitor.wait()
    names = re.findall(r'member=SetProgram\n   string "(.*)"', log.read_text())
    # Between the applications no window or the desktop icons have the focus.
    sent = [name for name in names if name not in ('', 'com.rastersoft.ding')]
    expect('Focused programs', sent, ['org.gnome.TextEditor', 'firefox', 'Punto-gtk3.py'])
    report('Focused programs: none after the last window was closed',
           names[-1:] in ([''], ['com.rastersoft.ding']), repr(names))


def enabled():
    return output('gsettings', 'get', 'org.punto.ibus', 'enabled')


def menu():
    pointer = Pointer()
    for expected, setting in ((WORD, 'false'), (CONVERTED, 'true')):
        app = Editor()
        pointer.click('Punto')
        pointer.click('Enabled')
        expect(f'Switch in the menu: enabled is {setting}', enabled(), setting)
        keyboard.chord('esc')
        time.sleep(0.5)
        one_word()
        expect(f'Switch in the menu: the word with enabled {setting}', app.text(), expected)
        app.close()


def extension_state():
    found = re.search(r'State: (\w+)', output('gnome-extensions', 'info', EXTENSION))
    return found.group(1) if found else ''


def lock():
    app = Editor()
    session = output('loginctl', 'show-user', os.environ['USER'], '-p', 'Display', '--value')
    key = ('org.gnome.desktop.lockdown', 'disable-lock-screen')
    before = output('gsettings', 'get', *key)
    subprocess.run(['gsettings', 'set', *key, 'false'], check=True)
    subprocess.run(['loginctl', 'lock-session', session], check=True)
    time.sleep(3)
    locked = output('loginctl', 'show-session', session, '-p', 'LockedHint', '--value')
    state = extension_state()
    report('Lock screen: locked, the extension is not active', locked == 'yes' and state not in ('ACTIVE', ''),
           f'locked: {locked}, state: {state}')
    subprocess.run(['loginctl', 'unlock-session', session], check=True)
    time.sleep(3)
    subprocess.run(['gsettings', 'set', *key, before], check=True)
    report('Lock screen: the extension is active again', extension_state() == 'ACTIVE', extension_state())
    expect('Lock screen: layout after the word', one_word(), 'punto-ru')
    expect('Lock screen: the word', app.text(), CONVERTED)
    app.close()


def password():
    app = FirefoxPassword()
    keyboard.type(WORD)
    keyboard.chord('pause')
    time.sleep(0.6)
    expect('Password field in Firefox stays as typed', app.text(), WORD)
    app.close()


def long_text():
    start = 'lorem ipsum ' * 375
    app = Editor(start)
    keyboard.chord('leftctrl', 'end')
    keyboard.type(WORD)
    time.sleep(0.4)
    keyboard.chord('pause')
    time.sleep(0.8)
    text = app.text()
    report('Word behind 4500 characters', text == start + CONVERTED, '' if text == start + CONVERTED else text[-30:])
    app.close()


def first():
    app = Editor()
    keyboard.type(WORD)
    time.sleep(0.3)
    keyboard.chord('pause')
    time.sleep(0.6)
    expect('Word in the first field', app.text(), CONVERTED)
    app.close()
    set_layout('punto-us')  # the next session starts with it and needs no key for that


def bare():
    """The extension without the engine and its settings; started by `gnome.sh bare` in a new session."""
    global started
    started = time.time() - int(output('ps', '-o', 'etimes=', '-p', shell_process())) - 2
    report('Without the engine: the extension is active', extension_state() == 'ACTIVE', extension_state())
    app = Editor.__new__(Editor)  # no Punto layout to choose
    app.start('')
    keyboard.type(WORD)
    time.sleep(0.3)
    expect('Without the engine: typing', app.text(), WORD)
    app.close()


APPS = {
    'editor': ('GNOME Text Editor', Editor),
    'firefox': ('Firefox', Firefox),
    'terminal': ('gnome-terminal', Terminal),
    'writer': ('LibreOffice Writer', Writer),
    'xwayland': ('GTK3 under XWayland', Gtk3),
}
PARTS = {
    'first': first,
    **{part: lambda app=app: field(*app) for part, app in APPS.items()},
    **{f'{part}-stopped': lambda app=APPS[part]: words(*app, True) for part in ('editor', 'firefox', 'terminal')},
    **{f'{part}-restore': lambda app=app: restore(*app) for part, app in APPS.items() if part != 'writer'},
    # In the other applications the old layout may apply to the first letters: a known limit.
    **{f'{part}-typing': lambda app=app, required=9 if part == 'editor' else 0: typing(*app, required)
       for part, app in APPS.items() if part != 'writer'},
    'switch': switch_window,
    'password': password,
    'long': long_text,
    'revive': revive,
    'program': program,
    'menu': menu,
    'lock': lock,
    'bare': bare,
}


def shell_process():
    return subprocess.run(['pgrep', '-xo', '-u', str(os.getuid()), 'gnome-shell'], capture_output=True,
                          text=True).stdout.strip()


parts = sys.argv[1:] or [part for part in PARTS if part not in ('first', 'bare')]
if unknown := set(parts) - PARTS.keys():
    sys.exit(f'unknown part: {", ".join(unknown)}\n{__doc__}')
keyboard = Keyboard()
started = time.time()
shell = shell_process()
for part in parts:
    PARTS[part]()
report('gnome-shell was not restarted', bool(shell) and shell == shell_process())
errors = [line for line in output('journalctl', '-q', '-o', 'cat', f'--since=@{int(started)}', '_COMM=gnome-shell',
                                f'_UID={os.getuid()}').splitlines() if 'punto' in line.replace(str(HOME), '').lower()]
report('no message about the extension in the log', not errors, '\n'.join(errors))
sys.exit(1 if failures else 0)
