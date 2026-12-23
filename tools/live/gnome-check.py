#!/usr/bin/python3
"""Runs in the GNOME session of the machine under test; started by gnome.sh.

gnome-check.py [part...]
  first      one word in GNOME Text Editor
  editor firefox terminal writer xwayland
             10 words each, a word restored by a second Pause, a capital letter right after Pause; the first
             three also with the application stopped for 150 ms at the moment of Pause
  switch     Alt+Tab right after Pause with the editor idle and stopped, and back
  password   a password field in Firefox
  long       a word behind 4500 characters
"""
import http.server
import os
import pathlib
import re
import signal
import subprocess
import sys
import threading
import time

from evdev import UInput, ecodes as e

HOME = pathlib.Path.home()
WORDS = 10
WORD, CONVERTED = 'ghbdtn', 'привет'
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


class App:
    """A started application with one text field that has the focus."""
    process_name = ''

    def __init__(self, text=''):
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
        subprocess.run(['gsettings', 'set', 'org.gnome.TextEditor', 'restore-session', 'false'], check=True)
        self.run('gnome-text-editor', str(self.file))
        time.sleep(3)

    def text(self):
        keyboard.chord('leftctrl', 's')
        time.sleep(0.7)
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


def words(name, app_class, stopped):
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
    right = received.count(CONVERTED)
    report(f'{name}, {"stopped for 150 ms" if stopped else "idle"}: {right} of {WORDS} words',
           right == WORDS == len(received), '' if right == WORDS == len(received) else repr(received))
    app.close()


def field(name, app_class, can_stop):
    words(name, app_class, False)
    if can_stop:
        words(name, app_class, True)
    app = app_class()
    keyboard.type('ab ' + WORD)
    time.sleep(0.25)
    keyboard.chord('pause')
    time.sleep(0.6)
    keyboard.chord('pause')
    time.sleep(0.6)
    keyboard.type(' ' + WORD)
    keyboard.chord('pause')
    keyboard.type('Xy')  # follows without a gap
    time.sleep(0.6)
    expect(f'{name}: Pause twice, then Shift+x and y right after Pause', app.text(),
           f'ab {WORD} {CONVERTED}Xy')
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


PARTS = {
    'first': first,
    'editor': lambda: field('GNOME Text Editor', Editor, True),
    'firefox': lambda: field('Firefox', Firefox, True),
    'terminal': lambda: field('gnome-terminal', Terminal, True),
    'writer': lambda: field('LibreOffice Writer', Writer, False),
    'xwayland': lambda: field('GTK3 under XWayland', Gtk3, False),
    'switch': switch_window,
    'password': password,
    'long': long_text,
}


def shell_process():
    return subprocess.run(['pgrep', '-xo', '-u', str(os.getuid()), 'gnome-shell'], capture_output=True,
                          text=True).stdout.strip()


parts = sys.argv[1:] or [part for part in PARTS if part != 'first']
if unknown := set(parts) - PARTS.keys():
    sys.exit(f'unknown part: {", ".join(unknown)}\n{__doc__}')
keyboard = Keyboard()
shell = shell_process()
for part in parts:
    PARTS[part]()
report('gnome-shell was not restarted', bool(shell) and shell == shell_process())
sys.exit(1 if failures else 0)
