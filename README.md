# Punto

**Website: [devlab.by/punto](https://devlab.by/punto)** · **Downloads: [Releases](https://github.com/pet-projects-devlab/punto/releases)**

Punto fixes text typed in the wrong keyboard layout on Linux. You type `ghbdtn`, press **Pause**, and the word
becomes `привет`; the system layout switches too. It works on KDE Plasma with the Fcitx5 input method, on X11
and Wayland, on Hyprland with Fcitx5, and on GNOME 50 with IBus (Ubuntu 26.04), for the Russian and US
layouts. Conversion is manual only: Punto never guesses or switches on its own.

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
- Program exceptions: Punto stays off in the programs you list. Add the current one from the tray menu (KDE, Hyprland) or the panel menu (GNOME).
- The tray icon on KDE and Hyprland (blue when on, gray when off) or the icon in the GNOME panel turns Punto on and off and opens the settings.
- Hotkeys and the exception list are set on KDE in the Fcitx5 settings, **Input Method → Configure addons → Punto** (on Ubuntu, Debian and Hyprland in the program **Fcitx 5 Configuration**, command `fcitx5-config-qt`), and on
  GNOME in the window that **Settings** in the menu of the panel icon opens.

> **Illustrated guide to using Punto: [punto-guide.pdf](setup/punto-guide.pdf)** (PDF, 12 pages, in Russian). It shows every
> action with examples, the hotkeys and how to change them, the icon, the exceptions, the limits, and what to do when a key does nothing.

Limits on KDE: LibreOffice Writer in a Plasma session does not pass keys to Fcitx5 by default, so Punto does nothing there. Started with `QT_IM_MODULE=fcitx`, it gets plain **Pause**; the selection hotkeys stay off in LibreOffice.

Limits on GNOME: the selection hotkeys are refused with a message in terminals, LibreOffice, xterm and other fields that
do not report their text; **Pause** works there. They are also refused for more than 3900 bytes of text (about 1900 Russian
letters). Undoing a long selection in Firefox takes about 250 ms per 50 characters.

Pasting in GNOME terminals: while a Russian layout is active, **Ctrl+Shift+V** does nothing in Ptyxis (the terminal of Ubuntu
26.04) and GNOME Console, with or without Punto. Use **Ctrl+Shift+Insert** there or switch to the English layout first.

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
> [fcitx5-setup-kde.pdf](setup/fcitx5-setup-kde.pdf)** (PDF, in Russian). It shows every step in the windows of KDE and Fcitx5 for all six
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

For Hyprland there are scripts of their own, see [Hyprland](#hyprland).

Run it in the Plasma session as your normal user, in the folder that holds it, for example on Ubuntu:

```bash
bash fcitx5-setup-ubuntu.sh
```

In a Wayland session everything works right after it; the script says when a new login is needed, as for the X11 session of Ubuntu and Debian.
Programs that were open during the run may need a restart. The script

- installs Fcitx5 with the package manager of the distribution (only this step asks for `sudo`);
- selects Fcitx5 as the virtual keyboard of Plasma and puts the US and Russian layouts into one group; Fcitx5 switches the layouts
  from now on, so English (US) stays as the only layout in the KDE settings;
- turns off everything with which KDE itself switches layouts, the options such as "Ctrl+Shift", also when they are set for the whole system, and all shortcuts of its layout
  switcher (Meta+Alt+K and Meta+Alt+L too), and names what it removed. It changes nothing outside your home folder for this;
- sets **Left Ctrl+Left Shift** (in either order) and **Super+Space** to switch the layout, one layout for all windows. They are a KDE shortcut, "Switch the layout of Fcitx5", so they
  work everywhere in the Plasma session, also on the desktop and right after the login. Keys that you gave to another KDE action stay there, and the script says so;
- shows a flag in the tray, and the layout name in the screen centre when the layout changes;
- starts Fcitx5 again and starts the tray program of Punto when Punto is installed but not loaded yet.

Files that have to change are copied to `~/.config/fcitx5-setup-backup-<date>-<time>/` first; to go back, copy them from there. A
second run changes nothing when everything is in place. The scripts do not install Punto, do not upgrade the system (on Arch and
Manjaro run `sudo pacman -Syu` first when the packages cannot be installed) and refuse other distributions, also derived ones.
Input methods and hotkeys that you had set in Fcitx5 are replaced; the old settings are in the backup.

**You used an older version of the script?** Its hotkeys worked in text fields only. Download the new one and run it once: it moves the hotkeys to KDE. Other
global options of Fcitx5 that you changed yourself go back to their defaults; the old file is in the backup folder that the script names.

What to know about the hotkeys:

- They act when the keys are released, and there is no time limit for holding them.
- On Wayland the key pressed second has to be a left one. After the first run this begins with the next login; until then the right keys switch too. In an X11 session both sides always switch. More in
  [Troubleshooting](#troubleshooting).
- In an X11 session the flag in the tray stays as it is while the desktop itself has the focus, although the layout does switch.
- They do not work on the lock screen and the login screen.
- The scripts for KDE and for [Hyprland](#hyprland) write the same hotkeys of Fcitx5, so for one user the last run wins: after the one for Hyprland a press in Plasma switches twice, after the
  one for KDE Hyprland has no hotkey. Run the one for the desktop you use.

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

**Left Ctrl+Shift does not switch the layout.** On KDE the keys belong to a shortcut of KDE that tells Fcitx5 to switch. Three things can be wrong: an older
version of the script set up the system (the keys then work in text fields only), another KDE action has the keys, or a switch option such as "Ctrl+Shift" is
still on and keeps the second key from everybody, even when KDE has only one layout. Running the current script repairs the first and the last, and names the action in the
second case. By hand, in this order:

- In windows:
  1. **System Settings → Keyboard → Keyboard → Configure Switching…**: clear both keys under **Shortcuts** and **Change layout** under **Legacy Shortcuts**, **Apply**.
     An option set for the whole system (`localectl status | grep Options` shows `grp:`) is not visible here. To switch it off, press **Key Bindings** at the top right of the **Keyboard** page,
     tick **Configure keyboard options** and press **Apply**. This turns off the other options of the system too, so tick there those that you want to keep.
  2. **System Settings → Keyboard → Shortcuts**. When the list has **Switch the layout of Fcitx5**, choose it and go on with the keys. Otherwise choose **Add New → Command or
     Script…**, paste this line as the command, give it a name and press **Add**:

     ```text
     sh -c "busctl --user --auto-start=no call org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1 Toggle >/dev/null 2>&1 || :"
     ```

  3. When **Ctrl+Shift** and **Meta+Space** are there on the right already, go to step 4. Otherwise press **Add…** under **Custom shortcuts** and then Ctrl+Shift; once more **Add…** and
     Meta+Space; **Apply**. KDE asks when another action has the keys: **Reassign** takes them from it. In a small window the button can be hidden, so make the window larger.
     The button must then read **Ctrl+Shift**. When it reads **Control** or **Shift**, a switch option is still on: remove that key, because each press of it alone would switch the layout, do step 1
     again and add Ctrl+Shift once more.
  4. Start the settings of Fcitx5 with the command `fcitx5-config-qt` (KDE does not show this program in its menu everywhere), open **Global Options** and remove every key of **Toggle Input Method** and **Enumerate Input Method Forward**, so that both are
     **Empty**; **Apply**. On Debian the first is named **Trigger Input Method**. Do not skip this step: when Fcitx5 and KDE both have the keys, one press switches twice.
- By command, in a terminal of the Plasma session. The first three lines show the KDE options of your user, whether they replace those of the system, and those of the system. When the first line shows
  others than those with `grp:`, write them, separated by commas, between the quotes of the fourth line, also `punto:second_left`. Add those of the system only when the second line is not `true`.

  ```bash
  kreadconfig6 --file kxkbrc --group Layout --key Options
  kreadconfig6 --file kxkbrc --group Layout --key ResetOldOptions
  localectl status | grep Options
  kwriteconfig6 --notify --file kxkbrc --group Layout --key Options ""
  kwriteconfig6 --notify --file kxkbrc --group Layout --key ResetOldOptions true
  dbus-send --session --type=signal /Layouts org.kde.keyboard.reloadConfig
  ```

  Then ask KDE who has the keys. Two lines that end with `[[]]}` mean that they are free, and a line with `fcitx5-switch-layout.desktop` that our shortcut is there already:

  ```bash
  shortcuts() { busctl --user --json=short call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel "$@"; }
  for key in 83886112 268435488; do shortcuts globalShortcutsByKey '(ai)(i)' 4 $key 0 0 0 0; done
  ```

  Any other name is the action that has Ctrl+Shift (first line) or Meta+Space (second line). Free the keys in **System Settings → Keyboard → Shortcuts** before you go on, because KDE may give
  them to both actions without a warning. The switch of KDE itself is there under **System Services → Keyboard Layout Switcher**: open the action with its arrow, remove the key with the bin, **Apply**. Then make the shortcut. The last command takes the keys from Fcitx5 only when KDE has accepted both:

  ```bash
  mkdir -p ~/.local/share/kglobalaccel
  cat > ~/.local/share/kglobalaccel/fcitx5-switch-layout.desktop <<'EOF'
  [Desktop Entry]
  Type=Application
  Name=Switch the layout of Fcitx5
  Exec=sh -c "busctl --user --auto-start=no call org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1 Toggle >/dev/null 2>&1 || :"
  NoDisplay=false
  StartupNotify=false
  X-KDE-Shortcuts=Ctrl+Shift,Meta+Space
  EOF
  shortcuts doRegister as 4 fcitx5-switch-layout.desktop _launch "Switch the layout of Fcitx5" "Switch the layout of Fcitx5"
  shortcuts setShortcutKeys 'asa(ai)u' 4 fcitx5-switch-layout.desktop _launch x x 2 4 83886112 0 0 0 4 268435488 0 0 0 6 |
    grep 83886112 | grep 268435488 && {
      for list in TriggerKeys EnumerateForwardKeys; do
        for key in 0 1 2 3; do kwriteconfig6 --file fcitx5/config --group Hotkey/$list --key $key --delete ""; done
        kwriteconfig6 --file fcitx5/config --group Hotkey --key $list ""
      done
      busctl --user --auto-start=no call org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1 ReloadConfig
    }
  ```

  When the last command prints nothing, KDE did not accept the keys and Fcitx5 keeps its own: use the steps in windows.

**The right Ctrl and Shift switch the layout too, or you want them to.** KDE does not tell the left keys from the right ones. In a Wayland session a small keyboard option, `punto:second_left`, keeps
a right key from switching when it is pressed second; the right keys work as usual for everything else. It acts from the login after the first run of the script. A right key that is held
*before* the left one still counts. In an X11 session the option does nothing and both sides switch. The script leaves it out when an option of yours gives the right Ctrl or Shift another function, and says so.
To let the right keys switch on Wayland too, remove what the script added, then log out and in:

- `punto:second_left` from the line `Options=` in `~/.config/kxkbrc`;
- the lines from `// >>> fcitx5-setup` to `// <<< fcitx5-setup` in `~/.config/xkb/rules/evdev`; delete the file when only `! include %S/evdev` is left;
- the file `~/.config/xkb/symbols/punto`.

The next run of the script adds it again.

**The layout switches twice, or Russian letters appear while the tray shows the US flag.** KDE still has two layouts and a switch of its own,
so KDE and Fcitx5 both switch.

The same happens when Fcitx5 still has hotkeys of its own beside the shortcut of KDE, for example after the script for Hyprland: run the script for KDE again, or do step 4 above.

- In windows: **System Settings → Keyboard**, in the list **Layouts** remove Russian, so that only English (US) is left; under **Configure
  Switching…** clear both keys under **Shortcuts** and **Change layout** under **Legacy Shortcuts**; **Apply**.
- By command (for the options see above):

  ```bash
  kwriteconfig6 --notify --file kxkbrc --group Layout --key LayoutList us
  for name in "Switch to Next Keyboard Layout" "Switch to Last-Used Keyboard Layout"; do
    busctl --user --auto-start=no call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel setForeignShortcutKeys "asa(ai)" \
      4 "KDE Keyboard Layout Switcher" "$name" "Keyboard Layout Switcher" "$name" 0
  done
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

<a id="hyprland-arch-linux"></a>

### Hyprland

> [!IMPORTANT]
> **Prefer to set up Fcitx5 on Hyprland by hand? Read the illustrated guide:
> [fcitx5-setup-hyprland.pdf](setup/fcitx5-setup-hyprland.pdf)** (PDF, 14 pages, in Russian). It has every step for all six distributions, for
> `hyprland.lua` and `hyprland.conf`, and the common problems.

There is a script for each of the six distributions for which Punto has packages. Install the two packages for your distribution as on [KDE Plasma](#kde-plasma), then take its
script from the folder [setup](setup):

| Script | System | Where Hyprland comes from | Checked in December 2026 with |
|---|---|---|---|
| `fcitx5-setup-ubuntu-hyprland.sh` | Ubuntu 26.04 | the repository `universe` of Ubuntu | Hyprland 0.53.3, uwsm 0.25.2, Fcitx5 5.1.19 |
| `fcitx5-setup-debian-hyprland.sh` | Debian 13 | the [backports](https://backports.debian.org/Instructions/) of Debian | Hyprland 0.55.2, uwsm 0.27.3, Fcitx5 5.1.12 |
| `fcitx5-setup-fedora-hyprland.sh` | Fedora 45 | not in Fedora; the Copr `sdegler/hyprland` of a third party | Hyprland 0.57.2, uwsm 0.24.3, Fcitx5 5.1.25 |
| `fcitx5-setup-opensuse-hyprland.sh` | openSUSE Tumbleweed | openSUSE | Hyprland 0.57.2, uwsm 0.28.0, Fcitx5 5.1.23 |
| `fcitx5-setup-arch-hyprland.sh` | Arch Linux | Arch Linux | Hyprland 0.57.2, uwsm 0.28.0, Fcitx5 5.1.25 |
| `fcitx5-setup-manjaro-hyprland.sh` | Manjaro | Manjaro | Hyprland 0.57.2, uwsm 0.27.3, Fcitx5 5.1.25 |

Run it as your normal user in a terminal of the Hyprland session, for example on Debian:

```bash
bash fcitx5-setup-debian-hyprland.sh
```

You can also run it before you install Punto, and once more after it. Hyprland has to be there already: a script does not install it and adds no
repository, it only says where Hyprland comes from. It refuses other distributions, also derived ones such as EndeavourOS, Omarchy or Linux Mint.

All of this was checked in virtual machines without a graphics card. Real graphics hardware, several monitors and other bars than Waybar were not checked.

The script

- installs Fcitx5 from the distribution (only this step asks for `sudo`) and puts the US and Russian layouts into one group;
- sets **Left Ctrl+Left Shift** (in either order) and **Super+Space** to switch the layout, one layout for all windows;
- makes Fcitx5 and the tray program of Punto start at every login, in the plain session and in the one of uwsm. [Going back](#going-back) names the files that it writes for this.
  A `punto.desktop` or `org.fcitx.Fcitx5.desktop` of your own in `~/.config/autostart` is changed only when it keeps the program from starting in Hyprland. Lines of your own that start
  `fcitx5` or `punto` do no harm, but are no longer needed;
- starts both at once, so that no new login is needed;
- shows a flag of the layout beside the icon of Punto. For both you need a bar with a tray, for example Waybar; the hotkeys work without one.

It **never changes your Hyprland configuration**. It looks for settings there that keep Punto from working, prints the new value for each and
says that a step is still missing. Make the change and run the script again: it confirms when everything is right. These settings do harm:

- a `grp:` option in `kb_options`, a first layout other than `us` in `kb_layout`, or a variant of it in `kb_variant`. The layouts `us,ru` without a `grp:` option may stay;
- the variable `GTK_IM_MODULE` with a value other than `wayland`;
- a key binding on **Pause**, or one that switches the layout of Hyprland while it has two.

Files that have to change are copied to `~/.config/fcitx5-setup-backup-<date>-<time>/` first. Input methods and hotkeys that you had set in Fcitx5 are
replaced. A second run changes nothing when everything is in place.

It reads the file that your version of Hyprland uses: `hyprland.conf` up to 0.54, `hyprland.lua` from 0.57 on, and in 0.55 and 0.56 `hyprland.lua` when there is one, otherwise `hyprland.conf`.

#### Notes for single distributions

- **Fedora:** Fedora itself has no Hyprland. The Copr `sdegler/hyprland` belongs to a third party, not to Fedora or Punto, and you use it at your own risk. The script does not install the package `fcitx5-autostart` and asks you
  to remove it: it sets `GTK_IM_MODULE` in every session. If you install it later, Fcitx5 no longer starts by itself in other desktops, because the file of the script in `~/.config/autostart` hides the one of the package.
- **openSUSE:** the package of Hyprland has no entry for the uwsm session in the login screen. That session was checked with an entry made for the check.
- **Debian:** when `im-config` is installed, it would set input method variables in Hyprland. The script puts a line at the beginning of `~/.xinputrc` that turns it off in Hyprland only; other desktops stay as they were. A session that has the
  variables already needs a new login, the script says so.
- **Arch Linux, Manjaro, openSUSE:** Hyprland must have the systemd target `hyprland-session.target`; an older one has to be updated first.

#### Going back

These commands remove the files that the script made for the start; the line with `grep` leaves files of your own alone. On Arch Linux, Manjaro and openSUSE:

```bash
rm ~/.config/systemd/user/hyprland-session.target.d/fcitx5-setup.conf
grep -ls "Made by fcitx5-setup" ~/.config/autostart/{punto,org.fcitx.Fcitx5}.desktop | xargs -r rm
systemctl --user daemon-reload
```

On Fedora, Debian and Ubuntu:

```bash
systemctl --user stop fcitx5-setup-hyprland.path
rm ~/.config/systemd/user/default.target.wants/fcitx5-setup-hyprland.path
rm ~/.config/systemd/user/fcitx5-setup-hyprland.path ~/.config/systemd/user/fcitx5-setup-hyprland.service
grep -ls "Made by fcitx5-setup" ~/.config/autostart/{punto,org.fcitx.Fcitx5}.desktop | xargs -r rm
systemctl --user daemon-reload
```

On Debian also take the line out of `~/.xinputrc`; the second command removes the file when nothing else is in it:

```bash
sed -i "/fcitx5-setup-debian-hyprland/d" ~/.xinputrc
[ -s ~/.xinputrc ] || rm ~/.xinputrc
```

To get your old files back too, end Fcitx5 and copy them from the backup folder, whose name the script printed. Put it in the place of
the name here. The pause matters: Fcitx5 writes its settings when it ends.

```bash
pkill -x fcitx5; sleep 3
cp -r ~/.config/fcitx5-setup-backup-20261230-120000/. ~/
```

Then log out and in again. The session of uwsm still starts Fcitx5 where its package has an autostart file, as on Arch Linux and Manjaro.

#### Troubleshooting on Hyprland

First run the script again: it names most of these problems with file and line.

**Left Ctrl+Left Shift does nothing, or Russian letters appear while the flag is US.** Hyprland itself switches the layout. This command shows its options:

```bash
hyprctl getoption input:kb_options
```

Remove every part that begins with `grp:` from `kb_options` in `~/.config/hypr/hyprland.lua` or `hyprland.conf`, or in the file that sets it, and keep the others. Hyprland reads the file
when you save it.

**There are no English letters at all, or the letters are in other places.** The first layout of Hyprland must be `us` without a variant. These
commands show both:

```bash
hyprctl getoption input:kb_layout
hyprctl getoption input:kb_variant
```

Set `kb_layout = "us"` and `kb_variant = ""` in `hyprland.lua`, or `kb_layout = us` and `kb_variant =` in `hyprland.conf`. A single keyboard may have values of its own, in `hl.device` or a `device` block; `hyprctl devices` lists them.

**Punto does nothing in Firefox and other GTK programs.** The variable `GTK_IM_MODULE` is set, often from an older guide for Fcitx5. This command
shows it in a terminal of the Hyprland session:

```bash
env | grep GTK_IM_MODULE
```

Remove it where it is set, for example `hl.env` or `env =` in the Hyprland configuration, `~/.config/environment.d`, `~/.config/uwsm/env`, `~/.profile` or `/etc/environment`, then log out and
in again. The value `wayland` is fine, and so are `QT_IM_MODULE` and `XMODIFIERS`.

**Pause or Super+Space does nothing.** A key binding of Hyprland may take the key. This command lists the bindings:

```bash
hyprctl binds
```

Remove the binding, or give Punto another key in **Fcitx 5 Configuration**. The script finds a binding on the keys of Punto by itself. It does not
recognise everything: with `hyprland.lua` Hyprland does not say what a binding does, so the script looks for `switchxkblayout` in the bindings of your Lua files. A binding that calls a function defined
elsewhere, or another program, can switch the layout unnoticed: look for those yourself.

**There is no icon and no flag.** The bar needs a tray, in Waybar the module `tray`. The hotkeys work without it.

**There are two bars.** On Ubuntu and Debian the package of Waybar starts it in the uwsm session by itself. Remove your own start line of Waybar from the Hyprland configuration.

#### Limits on Hyprland

- Checked with foot, Kate, Firefox and Chromium, on Arch Linux also with an Electron program. Chromium and Electron need no start options. On Ubuntu Chromium was not checked, it is a snap there.
- In Chromium 156 of Debian 13 the hotkeys for the selection mostly do nothing on Hyprland, because it does not report its text there; the text and the layout stay as they were, and **Pause** works.
  Started as an X11 program, `chromium --ozone-platform=x11`, it converts selections too. On KDE Plasma of the same system it does so without the option.
- foot may lose a text that an input method sends while the screen changes at the same moment, so a converted word can vanish. It is rare in a window that has been open for a while and more frequent while Hyprland still animates a new one. Type it once more. This is a defect of foot and concerns every input method.
- X11 programs work when they talk to Fcitx5 over D-Bus; Chromium started as an X11 program was checked. In xterm Punto does not work.
- Firefox may swap a space and the letter after it when both arrive while the browser is busy for a moment, for example when you type on very fast right after
  **Pause**. This is a [known bug of GTK](https://gitlab.gnome.org/GNOME/gtk/-/issues/8431) and happens without Punto too, also on KDE. At normal typing speed it did not occur.
- There is no layout name in the screen centre as on KDE; the flag in the bar shows the layout.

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

- `setup/` — the scripts that set up Fcitx5 on KDE and Hyprland. They are generated: change `setup/src/`, then run `setup/generate.sh`.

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

On Hyprland run the script with `-hyprland` in its name, for example `setup/fcitx5-setup-arch-hyprland.sh`, in the Hyprland session; [Hyprland](#hyprland) says more.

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
