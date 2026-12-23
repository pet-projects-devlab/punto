#!/usr/bin/python3
"""Runs in the GNOME session of the machine under test; started by gnome.sh.

gnome-check.py [part...]
  first      one word in GNOME Text Editor, converted and restored
  editor firefox terminal writer xwayland
             10 words, each with one Pause, so the layout changes with each of them; then a word restored by
             a second Pause and two letters right after Pause
  editor-stopped firefox-stopped terminal-stopped
             the 10 words with the application stopped for 150 ms at the moment of Pause
  held       Enter, Tab, Shift and x pressed while the application is stopped at Pause, with x held down longer than that;
             in GNOME Text Editor and Firefox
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
  editor-selection firefox-selection gtk3-selection xwayland-selection
             10 words selected and converted with Shift+Pause, each restored by the same hotkey
  actions    the other three actions and their undo in GNOME Text Editor and Firefox
  selection-stopped
             5 conversions with the application stopped for 400 ms at the hotkey and text typed meanwhile
  selection-long
             selections of 3800 and 4500 bytes in GNOME Text Editor and Firefox
  selection-undo
             1000 characters converted and restored, 5 times (20 in Firefox) and once with the application stopped for
             400 ms
  selection-refused
             Ptyxis, xterm and LibreOffice Writer stay unchanged and the message appears; needs xterm
             and wl-clipboard
  selection-click
             5 times a double click on a word in Firefox, a click elsewhere and the hotkey
  selection-focus
             a selection in a file opened just now, and one that ended after another window had the focus
  exception  the switch for the focused program in the menu
  settings   the preferences window: menu entry, hotkeys, excluded programs; about a minute and a half
  region     a number with the decimal separator of the region ru_RU.UTF-8, which must be installed
  plain      without Punto: the plain layouts us and ru work; for gnome.sh remove
  bare       only for gnome.sh bare
Without parts: all except first, plain and bare.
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
preferences_processes = set()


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
        box, size = find_in_shell(name)
        if not box:
            sys.exit(f'{name!r} is not on the screen')
        self.click_at(box.x + box.width / 2, box.y + box.height / 2, size)
        time.sleep(0.7)

    def click_at(self, x, y, size, count=1):
        self.device.write(e.EV_ABS, e.ABS_X, round(x * self.RANGE / size[0]))
        self.device.write(e.EV_ABS, e.ABS_Y, round(y * self.RANGE / size[1]))
        self.device.syn()
        time.sleep(0.3)
        for value in (1, 0) * count:
            self.device.write(e.EV_KEY, e.BTN_LEFT, value)
            self.device.syn()
            time.sleep(0.05)


def accessible(application):
    """The root of the accessible elements of a running application."""
    import gi
    gi.require_version('Atspi', '2.0')
    from gi.repository import Atspi
    desktop = Atspi.get_desktop(0)
    for i in range(desktop.get_child_count()):
        node = desktop.get_child_at_index(i)
        if node is not None and node.get_name() == application:
            return Atspi, node
    return Atspi, None


def find_in_shell(name):
    """The box of a visible element of the Shell with this accessible name, if any, and the size of the screen."""
    Atspi, shell = accessible('gnome-shell')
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

    walk(shell)
    return found, size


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

    def peek(self):
        """The text now, read without any key: a key would end the undo."""
        return self.text()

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

    def peek(self):
        Atspi, root = accessible('gnome-text-editor')
        found = []

        def walk(node):
            if node is None:
                return
            if node.get_role() == Atspi.Role.TEXT and node.get_state_set().contains(Atspi.StateType.FOCUSED):
                found.append(Atspi.Text.get_text(node, 0, Atspi.Text.get_character_count(node)))
            for i in range(node.get_child_count()):
                walk(node.get_child_at_index(i))

        walk(root)
        return found[0].rstrip('\n') if found else None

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
    process_name = '^(/usr/bin/)?ptyxis( |$)'

    def start(self, text):
        self.file = pathlib.Path('/tmp/punto-terminal.txt')
        self.file.write_text('')
        # The empty lines are for selection_refused(): the bar of a full screen window covers the first ones.
        self.run('ptyxis', '-s', '--', 'sh', '-c', f'printf "\\n\\n\\n\\n\\n"; cat > {self.file}')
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
    environment = {'GDK_BACKEND': 'x11', 'GTK_IM_MODULE': 'ibus'}

    def start(self, text):
        self.file = pathlib.Path('/tmp/punto-gtk3.txt')
        self.file.write_text(text)
        script = pathlib.Path('/tmp/punto-gtk3.py')
        script.write_text(f'''
import gi
gi.require_version('Gtk', '3.0')
from gi.repository import Gtk
window, view = Gtk.Window(title='punto'), Gtk.TextView()
view.get_buffer().set_text(open('{self.file}').read())
view.get_buffer().connect('changed', lambda b: open('{self.file}', 'w').write(b.get_property('text')))
window.add(view); window.set_default_size(500, 300); window.show_all(); view.grab_focus(); Gtk.main()
''')
        self.run('python3', str(script), **self.environment)
        time.sleep(3)

    def text(self):
        return self.file.read_text()


class Gtk3Wayland(Gtk3):
    """The same as a Wayland application."""
    environment = {'GDK_BACKEND': 'wayland', 'GTK_IM_MODULE': 'wayland'}


class Xterm(Terminal):
    process_name = '^xterm'

    def start(self, text):
        self.file = pathlib.Path('/tmp/punto-terminal.txt')
        self.file.write_text('')
        self.run('xterm', '-e', f'cat > {self.file}', XMODIFIERS='@im=ibus')
        time.sleep(3)


class Firefox(App):
    process_name = '/snap/firefox/.*/firefox'
    field = '<textarea id=f rows=10 cols=80 autofocus></textarea>'
    value = ''
    options = ()

    def start(self, text):
        self.value, self.received = text, 0
        profile = HOME / 'snap/firefox/common/punto-check'
        profile.mkdir(parents=True, exist_ok=True)
        (profile / 'user.js').write_text(''.join(f'user_pref("{name}", {value});\n' for name, value in {
            'browser.aboutwelcome.enabled': 'false',
            'browser.shell.checkDefaultBrowser': 'false',
            'browser.startup.homepage_override.mstone': '"ignore"',
            'browser.sessionstore.resume_from_crash': 'false',
            'toolkit.startup.max_resumed_crashes': '-1',
            'datareporting.policy.dataSubmissionEnabled': 'false',
            'termsofuse.bypassNotification': 'true',
            'signon.rememberSignons': 'false',
        }.items()))
        app = self
        lock = threading.Lock()

        class Page(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                self.send_response(200)
                self.send_header('Content-Type', 'text/html; charset=utf-8')
                self.end_headers()
                self.wfile.write(f'''<!doctype html>{app.field}<script>
f.value = {text!r}
let count = 0
f.oninput = () => fetch('/' + ++count, {{method: 'POST', body: f.value}})</script>'''.encode())

            def do_POST(self):
                value, number = self.rfile.read(int(self.headers['Content-Length'])).decode(), int(self.path[1:])
                with lock:
                    if number > app.received:  # requests may overtake each other
                        app.value, app.received = value, number
                self.send_response(204)
                self.end_headers()

            def log_message(self, *_):
                pass

        # With one thread, a connection that Firefox opens ahead and leaves idle holds up all reports for seconds.
        self.server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Page)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.run('firefox', '--profile', str(profile), '--new-instance', *self.options,
                 f'http://127.0.0.1:{self.server.server_port}/')
        time.sleep(9)

    def text(self):
        time.sleep(0.5)
        return self.value

    def close(self):
        super().close()
        self.server.shutdown()


class FirefoxFullscreen(Firefox):
    """The field begins 200 pixels away from the corner of the screen: a click there would open the overview."""
    field = '<body style="margin:200px"><textarea id=f rows=10 cols=40 autofocus style="font:40px monospace;border:0"></textarea>'
    options = ('--kiosk',)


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


def held():
    # What is pressed before the x that stays down, and what it leaves in the field.
    cases = {'x': ((), '[xч]'), 'Shift+x': (('leftshift',), '[XЧ]'), 'Enter, x': (('enter',), '\n[xч]'),
             'Tab, x': (('tab',), '\t[xч]')}
    for name, app_class in (APPS['editor'], APPS['firefox']):
        app = app_class()
        for keys, (before, expected) in cases.items():
            if app_class is Firefox and 'tab' in before:
                continue  # leaves the field
            right, details = 0, []
            for _ in range(3):
                set_layout('punto-us')
                keyboard.type(WORD)
                time.sleep(0.25)
                app.signal(signal.SIGSTOP)
                stopped = time.time()
                keyboard.chord('pause')
                for key in before:
                    keyboard.event(key, 1)
                    if key != 'leftshift':
                        keyboard.event(key, 0)
                keyboard.event('x', 1)
                time.sleep(max(0, stopped + 0.15 - time.time()))
                app.signal(signal.SIGCONT)
                time.sleep(0.25)
                keyboard.event('x', 0)
                if 'leftshift' in before:
                    keyboard.event('leftshift', 0)
                time.sleep(0.8)
                text = app.text()
                right += re.fullmatch(CONVERTED + expected, text) is not None
                details.append(text)
                keyboard.chord('leftctrl', 'a')
                keyboard.chord('backspace')
                time.sleep(0.3)
            report(f'{name}, stopped for 150 ms, {keys} held: {right} of 3 in order', right == 3, repr(details))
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


def select_word():
    keyboard.chord('leftctrl', 'leftshift', 'left')
    time.sleep(0.25)


def shift_pause():
    keyboard.chord('leftshift', 'pause')
    time.sleep(0.6)


def selection(name, app_class):
    app = app_class()
    converted, restored, details = 0, 0, []
    for i in range(WORDS):
        before = (WORD + ' ') * i
        keyboard.type(WORD)
        select_word()
        steps = []
        for expected, source in ((CONVERTED, 'punto-ru'), (WORD, 'punto-us')):
            shift_pause()
            text, current = app.peek(), layout()
            steps.append(text == before + expected and current == source)
            if not steps[-1]:
                details.append((text, current))
        converted += steps[0]
        restored += all(steps)
        keyboard.type(' ')
        if details:
            break  # the text before the next words would not be the expected one
    report(f'{name}: {converted} of {WORDS} selections converted, {restored} of {WORDS} restored',
           converted == restored == WORDS, repr(details) if details else '')
    app.close()


def actions():
    for name, app_class in (APPS['editor'], APPS['firefox']):
        app = app_class()
        for number, (selected, hotkey, result) in enumerate((
                (WORD, ('leftalt', 'pause'), WORD.upper()),
                ('privet', ('leftctrl', 'pause'), CONVERTED),
                ('247', ('leftctrl', 'leftshift', 'pause'), 'Two hundred forty-seven'))):
            before = app.peek() or ''
            keyboard.type(selected)
            select_word()
            for what, expected in (('', result), (', undone', selected)):
                keyboard.chord(*hotkey)
                time.sleep(0.6)
                expect(f'{name}: {"+".join(hotkey)}{what}', app.peek(), before + expected)
            # With a menu open this would not arrive.
            keyboard.type(' x ')
            time.sleep(0.3)
            expect(f'{name}: typing after it', (app.peek() or '').rstrip(), f'{before}{selected} x')
        expect(f'{name}: layout', layout(), 'punto-us')
        app.close()


def selection_stopped():
    for name, app_class in (APPS['editor'], APPS['firefox']):
        app = app_class()
        right, details = 0, []
        for _ in range(5):
            set_layout('punto-us')
            keyboard.type(WORD)
            select_word()
            app.signal(signal.SIGSTOP)
            stopped = time.time()
            keyboard.chord('leftshift', 'pause')
            keyboard.type(' x')
            time.sleep(max(0, stopped + 0.4 - time.time()))
            app.signal(signal.SIGCONT)
            time.sleep(1)
            text = app.text()
            right += text in (CONVERTED + ' x', CONVERTED + ' ч')  # the switch may overtake the held key
            details.append(text)
            keyboard.chord('leftctrl', 'a')
            keyboard.chord('backspace')
        report(f'{name}, stopped for 400 ms: {right} of 5 selections converted, followed by the text', right == 5,
               repr(details))
        app.close()


def selection_long():
    latin = 'ghbdtn yfv' * 200
    for name, app_class in (APPS['editor'], APPS['firefox']):
        for what, start, hotkey, expected in (
                # 1900 characters of 2 bytes, and 3800 of 1 byte that become as many bytes again.
                ('3800 bytes, Shift+Pause', 'ы' * 1900, ('leftshift', 'pause'), 's' * 1900),
                ('3800 bytes, Alt+Pause', (latin * 2)[:3800], ('leftalt', 'pause'), (latin * 2)[:3800].upper()),
                ('4500 bytes, Alt+Pause', 'abcdefghi ' * 450, ('leftalt', 'pause'), 'abcdefghi ' * 450)):
            app = app_class(start)
            keyboard.chord('leftctrl', 'a')
            time.sleep(0.3)
            keyboard.chord(*hotkey)
            time.sleep(1)
            text = app.peek()
            report(f'{name}: {what}', text == expected.rstrip('\n'),
                   '' if text == expected else f'{len(text or "")} characters, {(text or "")[:20]!r}')
            app.close()


def selection_undo():
    """The longest text that is undone. Too many BackSpaces at once end a Wayland application."""
    start, converted = 'ghbdtn yfv' * 100, 'привет нам' * 100

    def arrives(expected):
        begin = time.time()
        while time.time() - begin < 10:
            if app.peek() == expected:
                return time.time() - begin
            time.sleep(0.05)
        return None

    for name, app_class, count in ((*APPS['editor'], 5), (*APPS['firefox'], 20), (*APPS['xwayland'], 1)):
        app = app_class(start)
        right, details = 0, []
        for stopped in [0] * count + [0.4]:
            keyboard.chord('leftctrl', 'a')
            time.sleep(0.3)
            keyboard.chord('leftshift', 'pause')
            was_converted = arrives(converted) is not None
            time.sleep(0.6)
            keyboard.chord('leftshift', 'pause')
            if stopped:
                time.sleep(0.05)
                app.signal(signal.SIGSTOP)
                time.sleep(stopped)
                app.signal(signal.SIGCONT)
            took = arrives(start) if was_converted else None
            if stopped:
                report(f'{name}, stopped for 400 ms: 1000 characters restored', took is not None)
                break
            right += took is not None
            details.append('no' if took is None else f'{took:.1f} s')
            if took is None:
                break
            time.sleep(0.3)
        report(f'{name}: {right} of {count} times 1000 characters restored', right == count, ', '.join(details))
        app.close()


REFUSAL = 'Punto cannot change selected text in this program'


def message_shown():
    """Whether the message appears within a second."""
    end = time.time() + 1.2
    while time.time() < end:
        if find_in_shell(REFUSAL)[0]:
            return True
        time.sleep(0.05)
    return False


def selection_refused():
    pointer = Pointer()
    _, size = find_in_shell('')
    for name, app_class in (('Ptyxis', Terminal), ('xterm', Xterm)):
        app = app_class()
        # The whole screen, so that the word is in the corner.
        keyboard.chord(*(('f11',) if app_class is Terminal else ('leftalt', 'enter')))
        time.sleep(1.5)
        keyboard.type(WORD)
        time.sleep(0.3)
        pointer.click_at(24, 112 if app_class is Terminal else 8, size, 2)
        time.sleep(0.5)
        selected = output('timeout', '2', 'wl-paste', '-p', '-n') if shutil.which('wl-paste') else 'wl-paste is missing'
        subprocess.run(['shot', f'/tmp/refused-{name}.png'], check=False)
        keyboard.chord('leftshift', 'pause')
        keyboard.type('ab')
        report(f'{name}: the message is shown', message_shown())
        expect(f'{name}: the layout', layout(), 'punto-us')
        expect(f'{name}: the text, and typing goes on', app.text(), WORD + 'ab')
        expect(f'{name}: the word was selected', selected, WORD)
        app.close()
    app = Writer()
    keyboard.type(WORD)
    select_word()
    keyboard.chord('leftshift', 'pause')
    report('LibreOffice Writer: the message is shown', message_shown())
    expect('LibreOffice Writer: the layout', layout(), 'punto-us')
    expect('LibreOffice Writer: the text', app.text(), WORD)
    app.close()


def selection_click():
    pointer = Pointer()
    _, size = find_in_shell('')
    # A line of the field is about 47 pixels high, a letter 24 wide.
    app = FirefoxFullscreen(f'{WORD}\n\nab')
    unchanged = 0
    pointer.click_at(500, 318, size)
    subprocess.run(['shot', '/tmp/click.png'], check=False)
    for _ in range(5):
        pointer.click_at(260, 224, size, 2)
        time.sleep(0.7)
        pointer.click_at(500, 318, size)
        time.sleep(0.7)
        shift_pause()
        unchanged += app.peek() == f'{WORD}\n\nab' and layout() == 'punto-us'
    report(f'Firefox, click elsewhere after a double click: unchanged {unchanged} of 5', unchanged == 5, repr(app.value))
    pointer.click_at(260, 224, size, 2)
    time.sleep(0.7)
    shift_pause()
    expect('Firefox, double click alone: converted', app.peek(), f'{CONVERTED}\n\nab')
    app.close()


def selection_focus():
    for name, app_class in (APPS['editor'], ('GTK3 under Wayland', Gtk3Wayland)):
        app = app_class('ab ' + WORD)
        keyboard.chord('leftctrl', 'end')
        select_word()
        other = Terminal()
        other.close()
        time.sleep(0.5)
        keyboard.chord('end')
        time.sleep(0.3)
        shift_pause()
        expect(f'{name}: selection that ended after another window had the focus', app.peek(), 'ab ' + WORD)
        expect(f'{name}: layout', layout(), 'punto-us')
        select_word()
        shift_pause()
        expect(f'{name}: selected again', app.peek(), 'ab ' + CONVERTED)
        app.close()
    app = Editor('ab ' + WORD)
    keyboard.chord('leftctrl', 'end')
    select_word()
    shift_pause()
    expect('Selection in a file opened just now, nothing typed', app.text(), 'ab ' + CONVERTED)
    app.close()


def exception():
    pointer = Pointer()
    key = ('org.punto.ibus', 'excluded-programs')
    for expected in (WORD, CONVERTED):
        app = Editor()
        pointer.click('Punto')
        pointer.click('Do not work in Text Editor')
        keyboard.chord('esc')
        time.sleep(0.5)
        print('NOTE  excluded-programs:', output('gsettings', 'get', *key), flush=True)
        one_word()
        expect(f'Exception {"on" if expected == WORD else "off"}: the word', app.text(), expected)
        app.close()
    subprocess.run(['gsettings', 'reset', *key], check=True)


def setting(key, *value):
    """The value of a key of Punto; with `value` it is set first."""
    if value:
        subprocess.run(['gsettings', 'set', 'org.punto.ibus', key, *value], check=True)
    return output('gsettings', 'get', 'org.punto.ibus', key)


def wait_for(condition, limit=4):
    """The first result of `condition` that is true, or the last one."""
    end = time.time() + limit
    while not (result := condition()) and time.time() < end:
        time.sleep(0.1)
    return result


class Preferences:
    """The preferences window, driven by the accessible names of its elements."""

    def window(self):
        Atspi, _ = accessible('')
        desktop = Atspi.get_desktop(0)
        for i in range(desktop.get_child_count()):
            application = desktop.get_child_at_index(i)
            if application is None or application.get_name() == 'gnome-shell':
                continue
            for j in range(application.get_child_count()):
                window = application.get_child_at_index(j)
                if window is not None and window.get_name() == 'Punto':
                    preferences_processes.add(application.get_process_id())
                    return window
        return None

    def active(self):
        Atspi, _ = accessible('')
        window = self.window()
        return window is not None and window.get_state_set().contains(Atspi.StateType.ACTIVE)

    def open(self):
        subprocess.run(['gnome-extensions', 'prefs', EXTENSION], check=False, capture_output=True)
        wait_for(self.active)
        time.sleep(0.5)

    def close(self):
        # Esc would only close a dialog.
        if self.active():
            keyboard.chord('leftalt', 'f4')
            wait_for(lambda: not self.window())

    def nodes(self, root=None):
        """All elements on the screen inside `root`."""
        Atspi, _ = accessible('')
        root = root or self.window()

        def walk(node):
            if node is None or not node.get_state_set().contains(Atspi.StateType.SHOWING):
                return
            yield node
            for i in range(node.get_child_count()):
                yield from walk(node.get_child_at_index(i))

        return list(walk(root)) if root else []

    def find(self, name, role=None, action=None):
        """The first element with this name, with `action` only in the row of that action and the rows inside it."""
        root = None
        if action:
            root = self.find(action, 'list item')
            for _ in range(3):  # from the head of the row to the whole of it
                root = root and root.get_parent()
            if root is None:
                return None
        # A row with a switch has the role and the name of its switch, but no action.
        return next((node for node in self.nodes(root)
                     if node.get_name() == name and role in (None, node.get_role_name())
                     and (role != 'switch' or node.get_n_actions() > 0)), None)

    def shows(self, text):
        return self.find(text) is not None

    def press(self, name, role='button', action=None):
        node = wait_for(lambda: self.find(name, role, action))
        if node is None:
            report(f'Settings: {name!r} can be pressed', False)
        elif role == 'list item':  # a row has no action
            if self.walk_to(name):
                keyboard.chord('enter')
            else:
                report(f'Settings: the row {name!r} is reached with the keyboard', False)
        else:
            node.do_action(0)
        time.sleep(0.5)

    def walk_to(self, name):
        """Moves the focus to a row: with the arrow from row to row, otherwise with Tab."""
        Atspi, _ = accessible('')
        before = None
        for _ in range(40):
            focused = [node for node in self.nodes() if node.get_state_set().contains(Atspi.StateType.FOCUSED)]
            if any(node.get_name() == name and node.get_role_name() == 'list item' for node in focused):
                return True
            place = [node.path for node in focused]
            in_list = any(node.get_role_name() == 'list item' for node in focused)
            keyboard.chord('down' if in_list and place != before else 'tab')
            before = place
            time.sleep(0.15)
        return False

    def switched_on(self, name):
        Atspi, _ = accessible('')
        node = self.find(name, 'switch')
        return node is not None and node.get_state_set().contains(Atspi.StateType.CHECKED)


def record_hotkey(window, action, *hotkey):
    """Opens the dialog of the action and presses a hotkey in it."""
    window.press('Add hotkey', action=action)
    keyboard.chord(*hotkey)
    time.sleep(0.4)


def settings():
    keys = ('enabled', 'convert-word', 'convert-selection', 'invert-case', 'transliterate', 'excluded-programs')
    # A window left by an earlier run would only come to the front.
    subprocess.run(['pkill', '-f', 'org.gnome.Shell.Extensions'], check=False)
    try:
        settings_window()
    finally:
        for key in keys:
            subprocess.run(['gsettings', 'reset', 'org.punto.ibus', key], check=True)


def settings_window():
    window, pointer = Preferences(), Pointer()
    set_layout('punto-us')
    pointer.click('Punto')
    if not find_in_shell('Settings')[0]:
        report('Settings: the entry in the menu', False)
        keyboard.chord('esc')
    else:
        pointer.click('Settings')
    report('Settings: the menu opens the window and it has the focus', bool(wait_for(window.active, 8)))
    if not window.window():
        window.open()
    if not window.window():
        report('Settings: the window exists', False)
        return

    window.press('Enabled', 'switch')
    expect('Settings: switched off in the window', setting('enabled'), 'false')
    setting('enabled', 'true')
    setting('excluded-programs', "['firefox']")
    report('Settings: a change made elsewhere shows at once',
           bool(wait_for(lambda: window.switched_on('Enabled') and window.find('Firefox'))))
    setting('excluded-programs', '[]')

    word, selected, inverted = 'Convert last word', 'Convert selection', 'Change case of selection'
    for action in (word, selected):
        window.press(action, 'list item')
    record_hotkey(window, word, 'leftshift', 'pause')
    report('Settings: a used hotkey is refused and the dialog stays open',
           window.shows('Already used: Convert selection') and setting('convert-word') == "['Pause']")
    setting('transliterate', "['F8']")
    keyboard.chord('f8')
    time.sleep(0.4)
    report('Settings: a hotkey stored elsewhere while the dialog is open is refused',
           window.shows('Already used: Transliterate selection'))
    keyboard.chord('f9')
    time.sleep(0.4)
    report('Settings: F9 is stored and the dialog closed',
           setting('convert-word') == "['Pause', 'F9']" and not window.shows('Press the hotkey'), setting('convert-word'))
    record_hotkey(window, selected, 'leftctrl', 'leftshift', 'k')
    expect('Settings: a letter is stored for both layouts', setting('convert-selection'),
           "['<Shift>Pause', '<Control><Shift>k', '<Control><Shift>Cyrillic_el', '<Control><Shift>Cyrillic_EL']")
    window.press('Add hotkey', action=selected)
    keyboard.chord('esc')
    time.sleep(0.4)
    report('Settings: Esc closes the dialog, not the window', window.active() and not window.shows('Press the hotkey'))

    setting('invert-case', "['F9']")
    time.sleep(0.4)
    window.press('Reset to default', action=inverted)
    report('Settings: the reset button restores the default and goes away',
           setting('invert-case') == "['<Alt>Pause']" and window.shows('Alt+Pause')
           and not window.find('Reset to default', action=inverted), setting('invert-case'))
    window.press(inverted, 'list item')
    window.press('Remove Alt+Pause')
    report('Settings: the action shows Off after its only hotkey was deleted',
           setting('invert-case') == '@as []' and window.shows('Off'), setting('invert-case'))
    window.close()

    app = Editor()
    keyboard.type(WORD)
    time.sleep(0.3)
    keyboard.chord('f9')
    time.sleep(0.6)
    expect('Settings: the recorded hotkey works at once', app.text(), CONVERTED)
    app.close()
    letter_hotkey()
    excluded_program(window, pointer)


def letter_hotkey():
    app = Editor()
    right, details = 0, []
    for source, expected in (('punto-us', CONVERTED), ('punto-ru', WORD)):
        for caps_lock in (False, True):
            set_layout(source)
            keyboard.type(WORD)
            select_word()
            if caps_lock:
                keyboard.chord('capslock')
            keyboard.chord('leftctrl', 'leftshift', 'k')
            time.sleep(0.6)
            if caps_lock:
                keyboard.chord('capslock')
            text = app.peek()
            right += text == expected
            details.append((source, caps_lock, text))
            keyboard.chord('leftctrl', 'a')
            keyboard.chord('backspace')
            time.sleep(0.2)
    report(f'Settings: Ctrl+Shift+K in both layouts, without and with Caps Lock: {right} of 4', right == 4, repr(details))
    app.close()


def excluded_program(window, pointer):
    # Opened again: the process of the first window may still run.
    window.open()
    window.press('Add program')
    keyboard.type('text ed')  # the search has the focus
    time.sleep(0.5)
    window.press('Text Editor', 'list item')
    expect('Settings: the chosen program is stored', setting('excluded-programs'), "['org.gnome.TextEditor']")
    names = [node.get_name() for node in window.nodes()]
    report('Settings: each program and action has one row after the window was opened again',
           names.count('Remove Text Editor') == names.count('Add program') // 2 == 1
           and names.count('Convert last word') == 2)
    for expected in (WORD, CONVERTED):
        app = Editor()
        one_word()
        expect(f'Settings: the word in a program {"excluded" if expected == WORD else "deleted"} in the window',
               app.text(), expected)
        if expected == WORD:
            pointer.click('Punto')
            pointer.click('Settings')
            report('Settings: the menu brings the open window to the front', bool(wait_for(window.active)))
            window.press('Remove Text Editor')
            expect('Settings: the program is deleted', setting('excluded-programs'), '@as []')
        app.close()
    window.close()


def region():
    key = ('org.gnome.system.locale', 'region')
    before = output('gsettings', 'get', *key)
    subprocess.run(['gsettings', 'set', *key, 'ru_RU.UTF-8'], check=True)
    app = Editor('')
    keyboard.type('247')
    keyboard.chord('comma')
    keyboard.type('23')
    keyboard.chord('leftctrl', 'a')
    time.sleep(0.3)
    keyboard.chord('leftctrl', 'leftshift', 'pause')
    time.sleep(0.6)
    text = app.text()
    subprocess.run(['gsettings', 'set', *key, before], check=True)
    report('247,23 with the region ru_RU.UTF-8', text.startswith('Two hundred forty-seven') and ',' not in text, repr(text))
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
    # Reading it with text() would press a key, which ends the undo.
    expect('Word in the first field', app.peek(), CONVERTED)
    keyboard.chord('pause')
    time.sleep(0.6)
    expect('Word in the first field, restored', app.text(), WORD)
    expect('Word in the first field, layout', layout(), 'punto-us')
    app.close()
    set_layout('punto-us')  # the next session starts with it and needs no key for that


def plain():
    """A session after the undo of the setup and the removal of the package."""
    expect('Without Punto: the input sources', output('gsettings', 'get', 'org.gnome.desktop.input-sources', 'sources'),
           "[('xkb', 'us'), ('xkb', 'ru')]")
    punto, size = find_in_shell('Punto')
    report('Without Punto: not in the panel', size is not None and not punto, '' if size else 'the Shell was not read')
    app = Editor.__new__(Editor)  # no Punto layout to choose
    app.start('')
    for _ in range(2):
        keyboard.type('f')
        time.sleep(0.3)
        keyboard.chord('leftmeta', 'space')
        time.sleep(0.7)
    # Either layout may be the first one.
    expect('Without Punto: the key F in both layouts', sorted(app.text()), ['f', 'а'])
    app.close()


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
    window = Preferences()
    window.open()
    report('Without the settings: the window shows only the hint',
           window.shows('The Punto settings are not installed') and not window.find('Enabled')
           and not window.find('Hotkeys'), repr([node.get_name() for node in window.nodes()]))
    subprocess.run(['shot', '/tmp/bare.png'], check=False)
    window.close()


APPS = {
    'editor': ('GNOME Text Editor', Editor),
    'firefox': ('Firefox', Firefox),
    'terminal': ('Ptyxis', Terminal),
    'writer': ('LibreOffice Writer', Writer),
    'xwayland': ('GTK3 under XWayland', Gtk3),
}
PARTS = {
    'first': first,
    **{part: lambda app=app: field(*app) for part, app in APPS.items()},
    'held': held,
    **{f'{part}-stopped': lambda app=APPS[part]: words(*app, True) for part in ('editor', 'firefox', 'terminal')},
    **{f'{part}-restore': lambda app=app: restore(*app) for part, app in APPS.items() if part != 'writer'},
    # In the other applications the old layout may apply to the first letters: a known limit.
    **{f'{part}-typing': lambda app=app, required=9 if part == 'editor' else 0: typing(*app, required)
       for part, app in APPS.items() if part != 'writer'},
    **{f'{part}-selection': lambda app=app: selection(*app) for part, app in {
        'editor': APPS['editor'], 'firefox': APPS['firefox'], 'gtk3': ('GTK3 under Wayland', Gtk3Wayland),
        'xwayland': APPS['xwayland']}.items()},
    'actions': actions,
    'selection-stopped': selection_stopped,
    'selection-long': selection_long,
    'selection-undo': selection_undo,
    'selection-refused': selection_refused,
    'selection-click': selection_click,
    'selection-focus': selection_focus,
    'exception': exception,
    'settings': settings,
    'region': region,
    'switch': switch_window,
    'password': password,
    'long': long_text,
    'revive': revive,
    'program': program,
    'menu': menu,
    'lock': lock,
    'plain': plain,
    'bare': bare,
}


def shell_process():
    return subprocess.run(['pgrep', '-xo', '-u', str(os.getuid()), 'gnome-shell'], capture_output=True,
                          text=True).stdout.strip()


parts = sys.argv[1:] or [part for part in PARTS if part not in ('first', 'plain', 'bare')]
if unknown := set(parts) - PARTS.keys():
    sys.exit(f'unknown part: {", ".join(unknown)}\n{__doc__}')
subprocess.run(['gdbus', 'call', '--session', '--dest', 'org.gnome.Shell', '--object-path', '/org/gnome/Shell', '--method',
                'org.freedesktop.DBus.Properties.Set', 'org.gnome.Shell', 'OverviewActive', '<false>'],
               check=False, stdout=subprocess.DEVNULL)
time.sleep(1)
keyboard = Keyboard()
started = time.time()
shell = shell_process()
for part in parts:
    PARTS[part]()
report('gnome-shell was not restarted', bool(shell) and shell == shell_process())
errors = [line for line in output('journalctl', '-q', '-o', 'cat', f'--since=@{int(started)}', '_COMM=gnome-shell',
                                f'_UID={os.getuid()}').splitlines() if 'punto' in line.replace(str(HOME), '').lower()]
report('no message about the extension in the log', not errors, '\n'.join(errors))
if preferences_processes:
    errors = output('journalctl', '-q', '-o', 'cat', f'--since=@{int(started)}',
                    *(f'_PID={process}' for process in preferences_processes)).splitlines()
    # The VM has no graphics card, and libadwaita writes the last one by itself.
    errors = [line for line in errors
              if not re.search(r'^(libEGL|MESA)|GITypeInfo of property Adw\.PreferencesWindow::visible-page', line)]
    report('no message of the preferences in the log', not errors, '\n'.join(errors))
sys.exit(1 if failures else 0)
