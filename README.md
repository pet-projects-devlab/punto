# Punto

**Website: [devlab.by/punto](https://devlab.by/punto)** · **Downloads: [Releases](https://github.com/pet-projects-devlab/punto/releases)**

Punto fixes text typed in the wrong keyboard layout on Linux. You type `ghbdtn`, press **Pause**, and the word
becomes `привет`; the system layout switches too. It works on KDE Plasma with the Fcitx5 input method, on X11
and Wayland, for the Russian and US layouts. Conversion is manual only: Punto never guesses or switches on its own.
Support for GNOME with IBus and a GNOME Shell extension, with the same actions and hotkeys, is in development.

## What it does

| Hotkey | Action |
|---|---|
| **Pause** | Convert the last word typed in the wrong layout and switch the layout |
| **Shift+Pause** | Convert the selected text |
| **Alt+Pause** | Invert the letter case of the selection (fixes text typed with Caps Lock) |
| **Ctrl+Pause** | Transliterate the selection (`Привет` ↔ `Privet`) |
| **Ctrl+Shift+Pause** | Write the selected number or amount in words: `247-23` → `Двести сорок семь рублей 23 копейки` |

- Pressing the same hotkey again restores the original text.
- Number to words: roubles or dollars (`$`); English words when the English layout is active. The decimal separator follows the system locale.
- Program exceptions: Punto stays off in the programs you list. Add the current one from the tray menu.
- The tray icon (blue when on, gray when off) turns Punto on and off and opens the settings.
- Hotkeys and the exception list are set in the Fcitx5 settings: **Input Method → Configure addons → Punto**.

LibreOffice Writer in a Plasma session does not pass keys to Fcitx5 by default, so Punto does nothing there. Started with `QT_IM_MODULE=fcitx`, it gets plain **Pause**; the selection hotkeys stay off in LibreOffice.

## Installation

Download the two packages for your distribution from [Releases](https://github.com/pet-projects-devlab/punto/releases)
and install them in one command from the folder that holds them:

```bash
# Ubuntu / Debian
sudo apt install ./fcitx5-punto_0.3.2-1_amd64.deb ./punto_0.3.2-1_amd64.deb
# Fedora
sudo dnf install ./fcitx5-punto-0.3.2-1.fc45.x86_64.rpm ./punto-0.3.2-1.fc45.x86_64.rpm
# openSUSE
sudo zypper install --allow-unsigned-rpm ./fcitx5-punto-0.3.2-1.x86_64.rpm ./punto-0.3.2-1.x86_64.rpm
# Arch / Manjaro
sudo pacman -U ./fcitx5-punto-0.3.2-1-x86_64.pkg.tar.zst ./punto-0.3.2-1-x86_64.pkg.tar.zst
```

Then restart Fcitx5 (`fcitx5 -r`) or log out and in. Fcitx5 must have both the US and Russian keyboard layouts
in one input method group.

## Architecture

- `core/` — a portable C++20 library with all the logic: layout conversion, case, transliteration, number to
  words, program exceptions, and the controller every input-method adapter shares: what is erased, committed
  and switched, in which order and when, and the undo. It has no platform dependencies and is covered by unit
  tests.
- `fcitx5/` — the Fcitx5 addon, a thin adapter. It matches the hotkeys, passes the events of Fcitx5 to the
  controller and carries out its requests: replaces the text and switches the layout through Fcitx5.
- `tray/` — the Qt6 tray program `punto`. It talks to the addon over the Fcitx5 D-Bus interface.

## Building from source

You need CMake 3.25+, a C++20 compiler, gettext, the Fcitx5 development files (5.1.7+), Qt 6.4+ (Widgets, DBus)
for the tray program and Catch2 v3 for the tests.

```bash
cmake -S . -B build -G Ninja -DPUNTO_TRAY=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

`tools/package/build.sh <ubuntu|fedora|opensuse|arch|all>` builds the packages in podman containers.

## License

MIT, see [LICENSE](LICENSE).
