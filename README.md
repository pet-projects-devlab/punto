# Punto

**Website: [devlab.by/punto](https://devlab.by/punto)** · **Downloads: [Releases](https://github.com/pet-projects-devlab/punto/releases)**

Punto fixes text typed in the wrong keyboard layout on Linux. You type `ghbdtn`, press **Pause**, and the word
becomes `привет`; the system layout switches too. It works on KDE Plasma with the Fcitx5 input method, on X11
and Wayland, and on GNOME 50 with IBus (Ubuntu 26.04), for the Russian and US layouts. Conversion is manual only:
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
- Hotkeys and the exception list are set on KDE in the Fcitx5 settings, **Input Method → Configure addons → Punto** (on Ubuntu and Debian in the program **Fcitx 5 Configuration**), and on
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
# Ubuntu 26.04
sudo apt install ./fcitx5-punto_0.4.1-1+ubuntu26.04_amd64.deb ./punto_0.4.1-1+ubuntu26.04_amd64.deb
# Debian 13
sudo apt install ./fcitx5-punto_0.4.1-1+debian13_amd64.deb ./punto_0.4.1-1+debian13_amd64.deb
# Fedora
sudo dnf install ./fcitx5-punto-0.4.1-1.fc45.x86_64.rpm ./punto-0.4.1-1.fc45.x86_64.rpm
# openSUSE
sudo zypper install --allow-unsigned-rpm ./fcitx5-punto-0.4.1-1.x86_64.rpm ./punto-0.4.1-1.x86_64.rpm
# Arch / Manjaro
sudo pacman -U ./fcitx5-punto-0.4.1-1-x86_64.pkg.tar.zst ./punto-0.4.1-1-x86_64.pkg.tar.zst
```

On Ubuntu the packages are for 26.04 only, on Debian for 13 only (`lsb_release -rs` prints your release).

Then log out and in again, or run the setup script of the next section: in a Wayland session it loads Punto at once. Fcitx5 must have both the US and Russian keyboard layouts in one input method group; the script sets that up.

#### Setting up Fcitx5 with a script

> [!IMPORTANT]
> **Prefer to set up Fcitx5 by hand, or something does not work? Read the illustrated guide:
> [fcitx5-setup-kde.pdf](setup/fcitx5-setup-kde.pdf)** (PDF, 15 pages, in Russian). It shows every step in the windows of KDE and Fcitx5 for all six
> distributions, and what each common problem looks like and how to repair it.

A script from the folder [setup](setup) sets up Fcitx5 for Punto. You can run it before or after you install Punto. Take the one for
your distribution:

| Script | For | Checked with |
|---|---|---|
| `fcitx5-setup-ubuntu.sh` | Kubuntu or Ubuntu 26.04 with KDE Plasma, Wayland and X11 | 26.04.1, Plasma 6.6.7, Fcitx5 5.1.19 |
| `fcitx5-setup-debian.sh` | Debian 13 with KDE Plasma, Wayland and X11 | 13.8, Plasma 6.3.6, Fcitx5 5.1.12 |
| `fcitx5-setup-fedora.sh` | Fedora KDE, Wayland | 45, Plasma 6.8.4, Fcitx5 5.1.25 |
| `fcitx5-setup-opensuse.sh` | openSUSE Tumbleweed with KDE Plasma, Wayland | December 2026, Plasma 6.8.4, Fcitx5 5.1.23 |
| `fcitx5-setup-arch.sh` | Arch Linux with KDE Plasma, Wayland | December 2026, Plasma 6.8.4, Fcitx5 5.1.25 |
| `fcitx5-setup-manjaro.sh` | Manjaro KDE, Wayland | 27.1, Plasma 6.8.4, Fcitx5 5.1.25 |

Run it in the Plasma session as your normal user, in the folder that holds it, for example on Ubuntu:

```bash
bash fcitx5-setup-ubuntu.sh
```

In a Wayland session everything works right after it; the script says when a new login is needed, as for the X11 session of Ubuntu and Debian.
Programs that were open during the run may need a restart. The script

- installs Fcitx5 with the package manager of the distribution (only this step asks for `sudo`);
- selects Fcitx5 as the virtual keyboard of Plasma and puts the US and Russian layouts into one group; Fcitx5 switches the layouts
  from now on, so English (US) stays as the only layout in the KDE settings;
- removes what KDE itself uses to switch layouts, the options such as "Ctrl+Shift" and the shortcuts you had changed, and names what it
  removed;
- sets **Left Ctrl+Left Shift** (in either order) and **Super+Space** to switch the layout, one layout for all windows;
- shows a flag in the tray, and the layout name in the screen centre when the layout changes;
- starts Fcitx5 again and starts the tray program of Punto when Punto is installed but not loaded yet.

Files that have to change are copied to `~/.config/fcitx5-setup-backup-<date>-<time>/` first; to go back, copy them from there. A
second run changes nothing when everything is in place. The scripts do not install Punto, do not upgrade the system (on Arch and
Manjaro run `sudo pacman -Syu` first when the packages cannot be installed) and refuse other distributions, also derived ones.
Input methods and hotkeys that you had set in Fcitx5 are replaced; the old settings are in the backup.

On Debian two things are different:

- When a root password was set in the Debian installer, your user may not use `sudo`, and the script stops before it changes anything. Give your user the
  rights with this command, which asks for the root password, with your login name in place of `NAME`. Then restart the computer, because a new
  login alone may keep the old rights, and run the script again.

  ```bash
  su - -c "apt-get install -y sudo && usermod -aG sudo NAME"
  ```

- Debian installs `im-config` together with Fcitx5. In a Wayland session it sets input method variables, which Plasma does not need and Fcitx5 warns about.
  The script writes a `~/.xinputrc` that lets `im-config` work in X11 sessions only. If the variables are already set when you run it, it asks for a
  new login.

#### Troubleshooting

A run of the current script repairs these problems, also those that its first version left behind. The same repairs **with pictures** are in section 10 of the
[illustrated guide](setup/fcitx5-setup-kde.pdf) (PDF, in Russian). By hand:

**Left Ctrl+Shift does not switch the layout.** Either Fcitx5 has another hotkey (the first version of the script set only Super+Space
and Ctrl+Space), or the KDE keyboard settings still have a switch option such as "Ctrl+Shift": then Fcitx5 never sees the second key, even
when KDE has only one layout. Fcitx5 also ignores the keys when they are held longer than its time limit, 250 ms by default.

- In windows: **System Settings → Keyboard → Configure Switching…**, under **Legacy Shortcuts** clear **Change layout**, **Apply**. Then start
  the program **Fcitx 5 Configuration** and open its **Global Options**: click the button of **Toggle Input Method** and press Left Ctrl, then
  Left Shift; add a second entry with **+** and press them in the other order; remove Left Shift from **Temporarily Toggle Input Method**; set
  the time limit for modifier key shortcuts to 600; **Apply**. On Debian the first is named **Trigger Input Method**, the second **Temporally switch between
  first and current Input Method**.
- By command. The first line shows the KDE options: when there are others than those with `grp:`, write them into the second line.

  ```bash
  kreadconfig6 --file kxkbrc --group Layout --key Options
  kwriteconfig6 --notify --file kxkbrc --group Layout --key Options ""
  kwriteconfig6 --file fcitx5/config --group Hotkey/TriggerKeys --key 0 Control+Shift_L
  kwriteconfig6 --file fcitx5/config --group Hotkey/TriggerKeys --key 1 Shift+Control_L
  kwriteconfig6 --file fcitx5/config --group Hotkey/AltTriggerKeys --key 0 --delete ""
  kwriteconfig6 --file fcitx5/config --group Hotkey --key AltTriggerKeys ""
  kwriteconfig6 --file fcitx5/config --group Hotkey --key ModifierOnlyKeyTimeout 600
  busctl --user --auto-start=no call org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1 ReloadConfig
  ```

  On Debian also run this: the Plasma of Debian 13 does not notice the changed file by itself.

  ```bash
  dbus-send --session --type=signal /Layouts org.kde.keyboard.reloadConfig
  ```

The keys count when they are released, so a quick Ctrl+Shift+mouse click switches the layout too. Only the side of the key that is pressed
second counts: Left Ctrl, then the right Shift does not switch.

**The layout switches twice, or Russian letters appear while the tray shows the US flag.** KDE still has two layouts and a switch of its own,
so KDE and Fcitx5 both switch.

- In windows: **System Settings → Keyboard**, in the list **Layouts** remove Russian, so that only English (US) is left; under **Configure
  Switching…** clear **Change layout** in both groups, **Shortcuts** and **Legacy Shortcuts**; **Apply**.
- By command (for the options see above):

  ```bash
  kwriteconfig6 --notify --file kxkbrc --group Layout --key LayoutList us
  busctl --user --auto-start=no call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel setForeignShortcutKeys "asa(ai)" \
    4 "KDE Keyboard Layout Switcher" "Switch to Next Keyboard Layout" "Keyboard Layout Switcher" "Switch to Next Keyboard Layout" 0
  ```

  On Debian also run `dbus-send --session --type=signal /Layouts org.kde.keyboard.reloadConfig` after them.

**An empty place or a second Punto icon in the tray instead of the flag.** Plasma looks up the icon folders when it starts. If
`~/.local/share/icons/hicolor` was there already, made by another program, Plasma does not notice the flags that were added later. Without Punto
the place of the flag is empty; with Punto installed, Plasma shows a second Punto icon there. Log out and in, or run
`systemctl --user restart plasma-plasmashell`; the panel disappears for a moment.

**Punto does not start after the installation, or its icon stays gray.** The packages start Punto only at the next login, and a running Fcitx5 does not
look for new addons; the gray icon with the hint "Punto is unavailable" means that Fcitx5 runs without Punto. In a Wayland session `fcitx5 -r` does not help: the Fcitx5 that Plasma
started keeps running.

- In windows: log out and in. Without a new login: **System Settings → Keyboard → Virtual Keyboard**, choose **None**, **Apply**, then
  **Fcitx 5**, **Apply**, and start Punto from the application menu.
- By command:

  ```bash
  entry=$(kreadconfig6 --file kwinrc --group Wayland --key InputMethod)
  kwriteconfig6 --notify --file kwinrc --group Wayland --key InputMethod ""; sleep 3
  kwriteconfig6 --notify --file kwinrc --group Wayland --key InputMethod "$entry"
  systemd-run --user --collect punto
  ```

**On Debian Fcitx5 was installed without the script.** `im-config`, which came with it, then sets input method variables in the Wayland
session (`env | grep IM_MODULE` shows them), and it starts Fcitx5 itself when Plasma does not. Choose **Fcitx 5** in **System Settings → Keyboard → Virtual Keyboard**, **Apply**, and let
`im-config` work in X11 sessions only. The first command keeps a file that you may already have; it fails when there is none. Run
them once, then log out and in.

```bash
mv ~/.xinputrc ~/.xinputrc-old
echo '[ "$XDG_SESSION_TYPE" = wayland ] || run_im fcitx5' > ~/.xinputrc
```

### GNOME (Ubuntu 26.04)

Download `punto-gnome` from [Releases](https://github.com/pet-projects-devlab/punto/releases) and run in the folder that
holds it:

```bash
sudo apt install ./punto-gnome_0.4.1-1+ubuntu26.04_amd64.deb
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

## Building from source and installing

The packages from [Releases](https://github.com/pet-projects-devlab/punto/releases) are the recommended way, see
[Installation](#installation). An installation from source is not tracked by the package manager: it is not updated with the
system, and you remove it yourself. On Arch and Manjaro you can build a real package instead, see
[below](#arch-and-manjaro-a-package-from-source).

Remove the packages of Punto first if they are installed, because both ways write the same files. Run the commands as your normal
user, in this order.

### KDE Plasma from source

1\. Install what the build needs:

```bash
# Ubuntu 26.04 and Debian 13
sudo apt update
sudo apt install git cmake ninja-build g++ gettext libfcitx5core-dev libfcitx5config-dev libfcitx5utils-dev fcitx5-modules-dev qt6-base-dev
# Fedora 45
sudo dnf install git cmake ninja-build gcc-c++ gettext fcitx5-devel qt6-qtbase-devel
# openSUSE Tumbleweed
sudo zypper install git cmake ninja gcc-c++ gettext-tools fcitx5-devel qt6-widgets-devel qt6-dbus-devel
# Arch / Manjaro (this also upgrades the system)
sudo pacman -Syu --needed base-devel git cmake ninja fcitx5 qt6-base
```

2\. Build and install Punto. The prefix must be `/usr`: Fcitx5 looks for the addon only in its own folders.

```bash
git clone https://github.com/pet-projects-devlab/punto.git
cd punto
cmake -S . -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DPUNTO_TRAY=ON
cmake --build build
sudo cmake --install build
```

Keep the folder `punto`: the list of the installed files, which the removal needs, is in `build/install_manifest.txt`.

3\. Set up Fcitx5, if it is not set up yet, with the script for your distribution. It also installs Fcitx5 itself and its settings
window; [Setting up Fcitx5 with a script](#setting-up-fcitx5-with-a-script) says what it changes. Run one of these in the Plasma
session, in the folder `punto`:

```bash
# Ubuntu 26.04
bash setup/fcitx5-setup-ubuntu.sh
# Debian 13
bash setup/fcitx5-setup-debian.sh
# Fedora 45
bash setup/fcitx5-setup-fedora.sh
# openSUSE Tumbleweed
bash setup/fcitx5-setup-opensuse.sh
# Arch Linux
bash setup/fcitx5-setup-arch.sh
# Manjaro
bash setup/fcitx5-setup-manjaro.sh
```

4\. When the script asks for it, log out and in again. The icon of Punto is in the tray, and **Pause** converts the last word.

To remove Punto, run this in the folder `punto`, then log out and in again. Fcitx5 and its settings stay.

```bash
sudo xargs rm -v < build/install_manifest.txt
```

### Arch and Manjaro: a package from source

`makepkg` builds the two packages against the libraries of your system, so this also works on Manjaro, whose libraries can be older
or newer than those the released package was built with. The tests run during the build. The recipe needs an archive of the source, which
`git archive` makes:

```bash
sudo pacman -Syu --needed base-devel git
git clone https://github.com/pet-projects-devlab/punto.git
cd punto
version=$(sed -n 's/^pkgver=//p' packaging/arch/PKGBUILD)
git archive --prefix="fcitx5-punto-$version/" -o "packaging/arch/fcitx5-punto-$version.tar.gz" HEAD
cd packaging/arch
makepkg -si
```

Then go on with steps 3 and 4 above; the scripts are in the folder `setup` of `punto`. To remove the packages (on Arch there is also
`fcitx5-punto-debug`):

```bash
sudo pacman -R $(pacman -Qq | grep punto)
```

### GNOME from source

For Ubuntu 26.04 with GNOME 50 only.

1\. Install what the build needs:

```bash
sudo apt update
sudo apt install git cmake ninja-build g++ pkgconf libibus-1.0-dev libglib2.0-bin gjs
```

2\. Build and install Punto. The last command makes the settings of Punto known to the system.

```bash
git clone https://github.com/pet-projects-devlab/punto.git
cd punto
cmake -S . -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DPUNTO_FCITX5=OFF -DPUNTO_TRAY=OFF -DPUNTO_IBUS=ON -DPUNTO_GNOME=ON
cmake --build build
sudo cmake --install build
sudo glib-compile-schemas /usr/share/glib-2.0/schemas
```

Keep the folder `punto`: the removal needs `build/install_manifest.txt`.

3\. Turn Punto on for your user, without `sudo`:

```bash
punto-gnome-setup
```

4\. Log out and in again at once: until then only the US layout works.

To remove Punto, undo the setup first, otherwise the Russian layout is missing after the next login. Run this in the folder `punto`,
then log out and in again:

```bash
punto-gnome-setup --undo
sudo xargs rm -v < build/install_manifest.txt
sudo rm -r /usr/share/gnome-shell/extensions/punto@devlab.by
sudo glib-compile-schemas /usr/share/glib-2.0/schemas
```

## Development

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

`tools/package/build.sh <ubuntu|ubuntu-gnome|debian|fedora|opensuse|arch|all>` builds the packages in podman containers;
`ubuntu-gnome` gives `punto-gnome`, the others the two KDE packages. `ubuntu` and `ubuntu-gnome` are for Ubuntu 26.04, `debian` for Debian 13.

## License

MIT, see [LICENSE](LICENSE).
