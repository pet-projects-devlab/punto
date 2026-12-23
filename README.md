# Punto

**Website: [devlab.by/punto](https://devlab.by/punto)** · **Downloads: [Releases](https://github.com/pet-projects-devlab/punto/releases)**

Punto fixes text typed in the wrong keyboard layout on Linux. You type `ghbdtn`, press **Pause**, and the word
becomes `привет`; the system layout switches too. It works on KDE Plasma with the Fcitx5 input method, on X11
and Wayland, and on GNOME 46 with IBus (Ubuntu 24.04), for the Russian and US layouts. Conversion is manual only:
Punto never guesses or switches on its own.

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
- Program exceptions: Punto stays off in the programs you list. Add the current one from the tray menu (KDE) or the panel menu (GNOME).
- The tray icon on KDE (blue when on, gray when off) or the icon in the GNOME panel turns Punto on and off and opens the settings.
- Hotkeys and the exception list are set on KDE in the Fcitx5 settings, **Input Method → Configure addons → Punto**, and on
  GNOME in the window that **Settings** in the menu of the panel icon opens.

Limits on KDE: LibreOffice Writer in a Plasma session does not pass keys to Fcitx5 by default, so Punto does nothing there. Started with `QT_IM_MODULE=fcitx`, it gets plain **Pause**; the selection hotkeys stay off in LibreOffice.

Limits on GNOME: the selection hotkeys are refused with a message in terminals, LibreOffice, xterm and other fields that
do not report their text; **Pause** works there. They are also refused for more than 3900 bytes of text (about 1900 Russian
letters). Undoing a long selection in Firefox takes about 250 ms per 50 characters.

## Installation

### KDE Plasma

Download the two packages for your distribution from [Releases](https://github.com/pet-projects-devlab/punto/releases)
and install them in one command from the folder that holds them:

```bash
# Ubuntu 24.04
sudo apt install ./fcitx5-punto_0.4.0-1+ubuntu24.04_amd64.deb ./punto_0.4.0-1+ubuntu24.04_amd64.deb
# Ubuntu 26.04
sudo apt install ./fcitx5-punto_0.4.0-1+ubuntu26.04_amd64.deb ./punto_0.4.0-1+ubuntu26.04_amd64.deb
# Fedora
sudo dnf install ./fcitx5-punto-0.4.0-1.fc45.x86_64.rpm ./punto-0.4.0-1.fc45.x86_64.rpm
# openSUSE
sudo zypper install --allow-unsigned-rpm ./fcitx5-punto-0.4.0-1.x86_64.rpm ./punto-0.4.0-1.x86_64.rpm
# Arch / Manjaro
sudo pacman -U ./fcitx5-punto-0.4.0-1-x86_64.pkg.tar.zst ./punto-0.4.0-1-x86_64.pkg.tar.zst
```

On Ubuntu take the files with your release in the name (`lsb_release -rs` prints it): those for the other release do not install.

Then log out and in again. (In a Wayland session `fcitx5 -r` does not help: the Fcitx5 that Plasma started keeps running, without Punto.)
Fcitx5 must have both the US and Russian keyboard layouts in one input method group; the next section sets that up.

#### Setting up Fcitx5 with a script

If Fcitx5 is not set up yet, a script from the folder [setup](setup) does it. Take the one for your distribution:

| Script | For | Checked with |
|---|---|---|
| `fcitx5-setup-ubuntu.sh` | Kubuntu or Ubuntu 26.04 with KDE Plasma, Wayland and X11 | 26.04.1, Plasma 6.6.7, Fcitx5 5.1.19 |
| `fcitx5-setup-fedora.sh` | Fedora KDE, Wayland | 45, Plasma 6.8.4, Fcitx5 5.1.25 |
| `fcitx5-setup-opensuse.sh` | openSUSE Tumbleweed with KDE Plasma, Wayland | December 2026, Plasma 6.8.4, Fcitx5 5.1.23 |
| `fcitx5-setup-arch.sh` | Arch Linux with KDE Plasma, Wayland | December 2026, Plasma 6.8.4, Fcitx5 5.1.25 |
| `fcitx5-setup-manjaro.sh` | Manjaro KDE, Wayland | 27.1, Plasma 6.8.4, Fcitx5 5.1.25 |

Run it in the Plasma session as your normal user, in the folder that holds it, for example on Ubuntu:

```bash
bash fcitx5-setup-ubuntu.sh
```

Then log out and in again. The script

- installs Fcitx5 with the package manager of the distribution (only this step asks for `sudo`);
- selects Fcitx5 as the virtual keyboard of Plasma and puts the US and Russian layouts into one group; Fcitx5 switches the layouts
  from now on, so English (US) stays as the only layout in the KDE settings;
- sets **Super+Space** and **Ctrl+Space** to switch the layout, one layout for all windows;
- shows a flag in the tray, and the layout name in the screen centre when the layout changes.

Files that have to change are copied to `~/.config/fcitx5-setup-backup-<date>-<time>/` first; to go back, copy them from there. A
second run changes nothing when everything is in place. The scripts do not install Punto, do not upgrade the system (on Arch and
Manjaro run `sudo pacman -Syu` first when the packages cannot be installed) and refuse other distributions, also derived ones.
Input methods and hotkeys that you had set in Fcitx5 are replaced; the old settings are in the backup.

### GNOME (Ubuntu 24.04)

Download `punto-gnome` from [Releases](https://github.com/pet-projects-devlab/punto/releases) and run in the folder that
holds it:

```bash
sudo apt install ./punto-gnome_0.4.0-1_amd64.deb
punto-gnome-setup
```

Then log out and in again at once: until then only the US layout works. `punto-gnome-setup` puts the input sources
"Punto English" and "Punto Russian" in the place of your US and Russian layouts and turns the GNOME Shell extension on; every
user runs it once, without `sudo`.

To update, install the new file the same way and log out and in again; the setup is not needed again. To remove Punto, undo the
setup first, otherwise the Russian layout is missing after the next login:

```bash
punto-gnome-setup --undo
sudo apt remove punto-gnome
```

Then log out and in again.

## Architecture

- `core/` — a portable C++20 library with all the logic: layout conversion, case, transliteration, number to
  words, program exceptions, and the controller every input-method adapter shares: what is erased, committed
  and switched, in which order and when, and the undo. It has no platform dependencies and is covered by unit
  tests.
- `fcitx5/` — the Fcitx5 addon, a thin adapter. It matches the hotkeys, passes the events of Fcitx5 to the
  controller and carries out its requests: replaces the text and switches the layout through Fcitx5.
- `tray/` — the Qt6 tray program `punto`. It talks to the addon over the Fcitx5 D-Bus interface.
- `ibus/` — the IBus engine for GNOME, a second thin adapter over the same controller, with the input sources "Punto English"
  and "Punto Russian".
- `gnome/` — the GNOME Shell extension, which switches the input source for the engine and has the panel icon and the
  preferences window, and the command `punto-gnome-setup`.

- `setup/` — the scripts that set up Fcitx5 on KDE. They are generated: change `setup/src/`, then run `setup/generate.sh`.

## Building from source

You need CMake 3.25+, a C++20 compiler, gettext, the Fcitx5 development files (5.1.7+), Qt 6.4+ (Widgets, DBus)
for the tray program and Catch2 v3 for the tests.

```bash
cmake -S . -B build -G Ninja -DPUNTO_TRAY=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

The GNOME parts are off by default: `-DPUNTO_IBUS=ON` builds the IBus engine (IBus 1.5.29+ development files; `ibus` for the
tests), `-DPUNTO_GNOME=ON` installs the extension and the setup command (`gjs` for the tests). `-DPUNTO_FCITX5=OFF` leaves the
Fcitx5 addon out.

`tools/package/build.sh <ubuntu|ubuntu-26.04|fedora|opensuse|arch|ubuntu-gnome|all>` builds the packages in podman containers;
`ubuntu-gnome` gives `punto-gnome`, the others the two KDE packages. `ubuntu` and `ubuntu-gnome` are for Ubuntu 24.04.

## License

MIT, see [LICENSE](LICENSE).
