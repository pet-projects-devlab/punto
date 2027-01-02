#!/bin/bash
# Live checks of the setup scripts (setup/fcitx5-setup-<distro>.sh) in a KDE Plasma session on another machine, normally a VM: they change its
# settings, type into Kate and restart the session.
#
# PUNTO_KDE_SSH is the command that reaches the machine, e.g. "ssh user@vm". Needed there: sudo without password,
# automatic login to Plasma, Kate, Spectacle, python3-evdev and a user that may write to /dev/uinput.
#
# Usage, from the checkout root; DISTRO is ubuntu, debian, fedora, opensuse, arch or manjaro:
#   tools/live/kde-setup.sh DISTRO byhand VARIANT [folder]  a system where KDE switches layouts: US and Russian with the option
#                                                 ctrl_shift, lctrl_lshift or alt_shift, or with shortcuts (shortcut). "folder" makes an
#                                                 icon folder of another program and starts plasmashell again, so Plasma misses new icons
#   tools/live/kde-setup.sh DISTRO byhand system [OPTIONS]  keyboard options for the whole system, grp:ctrl_shift_toggle,compose:ralt without
#                                                 OPTIONS; log in after it
#   tools/live/kde-setup.sh DISTRO byhand taken [CODE]  give Ctrl+Shift to the overview of KWin, under the code 0x05000020 or the given one;
#                                                 check with "check state programs taken"
#   tools/live/kde-setup.sh DISTRO nosession [FILE]  stop the login manager, run the script (or FILE) without a session, then log in
#   tools/live/kde-setup.sh DISTRO setup [FILE]   copy the script (or FILE) there and run it in the session, as a user does it
#   tools/live/kde-setup.sh DISTRO again [punto]  run it a second time: the same Fcitx5 process, no new backup folder; with "punto", after
#                                                 the packages were installed: a new Fcitx5 process, no new backup folder
#   tools/live/kde-setup.sh DISTRO login          log out and in
#   tools/live/kde-setup.sh DISTRO x11            use the Plasma X11 session for the automatic login (SDDM), log in again; on ubuntu, where it
#                                                 is a package of its own, and on debian
#   tools/live/kde-setup.sh DISTRO logins [N]     N times (10) log out and in, each time with the check "session"
#   tools/live/kde-setup.sh DISTRO punto FILE...  install the packages of Punto; then log in again
#   tools/live/kde-setup.sh DISTRO check [part...]  parts of kde-check.py, which lists them (default: session hotkeys convert)
#   tools/live/kde-setup.sh DISTRO replace        fcitx5 -r in the session: which process is the parent of the new Fcitx5
#   tools/live/kde-setup.sh DISTRO shots FOLDER   copy the screenshots of the checks
set -euo pipefail

read -ra remote <<<"${PUNTO_KDE_SSH:?the ssh command that reaches the KDE machine}"
on_vm() { "${remote[@]}" "$@"; }
usage() { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0" >&2; exit 2; }

# Commands started over ssh do not have the environment of the graphical session. systemctl quotes values with special characters, so
# the variables of the input method come from Plasma itself, as for a program the user starts.
in_session='export XDG_RUNTIME_DIR=/run/user/$(id -u); export DBUS_SESSION_BUS_ADDRESS=unix:path=$XDG_RUNTIME_DIR/bus
while read -r line; do case $line in WAYLAND_DISPLAY=*|DISPLAY=*|XAUTHORITY=*|XDG_*=*|KDE_*=*|QT_*=*|GTK_*=*|XMODIFIERS=*|LANG=*)
export "$line";; esac; done < <(systemctl --user show-environment)
shell=$(pgrep -xo -u "$(id -u)" plasmashell) && while IFS= read -r -d "" line; do case $line in *_IM_MODULE*=*|XMODIFIERS=*|XDG_*=*)
export "$line";; esac; done <"/proc/$shell/environ"'

# Logs out through Plasma; the login manager logs in again by itself or, when it does not, after a restart.
login() {
    on_vm "$in_session"'
old=$(pgrep -xo -u "$(id -u)" plasmashell || true); pkill -x kate || true
busctl --user call org.kde.Shutdown /Shutdown org.kde.Shutdown logout >/dev/null 2>&1 || true
new_shell() { new=$(pgrep -xo -u "$(id -u)" plasmashell) && [ "$new" != "$old" ]; }
for i in $(seq 160); do
    new_shell && break
    [ "$i" -ne 60 ] || sudo systemctl restart display-manager
    sleep 0.5
done
new_shell || { echo "the session did not start" >&2; exit 1; }
for _ in $(seq 40); do pgrep -x fcitx5 >/dev/null && break; sleep 0.5; done
sleep 6'
}

check() {
    on_vm 'cat >/tmp/kde-check.py' <"$(dirname "$0")/kde-check.py"
    on_vm "$in_session
python3 /tmp/kde-check.py $*"
}

[ $# -ge 2 ] || usage
distro=$1 command=$2
shift 2
script=fcitx5-setup-$distro.sh
local_script=$(dirname "$0")/../../setup/$script
[ -f "$local_script" ] || usage

case $command in
    byhand)
        case ${1:-} in
            ctrl_shift | lctrl_lshift | alt_shift) options=compose:ralt,grp:${1}_toggle ;;
            shortcut) options=compose:ralt ;;
            system)
                on_vm "options=${2:-grp:ctrl_shift_toggle,compose:ralt}"'
if [ -e /etc/default/keyboard ]; then sudo sed -i "s/^XKBOPTIONS=.*/XKBOPTIONS=\"$options\"/" /etc/default/keyboard; fi
[ -e /etc/default/keyboard ] || sudo localectl set-x11-keymap us pc105 "" "$options"
sudo systemctl restart systemd-localed; localectl status'
                exit
                ;;
            taken)
                on_vm "$in_session
code=$((${2:-0x05000020}))"'
give() { busctl --user --auto-start=no call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel setForeignShortcutKeys "asa(ai)" 4 "$@"; }
# KDE gives no action the keys of another one, so ours lets go first, as with "Reassign" in the settings window.
give fcitx5-switch-layout.desktop _launch x x 0
give kwin Overview KWin "Toggle Overview" 1 4 "$code" 0 0 0; sleep 2
grep "^Overview=.*[a-z].*,.*,Toggle" ~/.config/kglobalshortcutsrc'
                exit
                ;;
            *) usage ;;
        esac
        [ "${2:-}" != folder ] || on_vm "$in_session"'
mkdir -p ~/.local/share/icons/hicolor/48x48/apps
cp /usr/share/icons/hicolor/48x48/apps/*.png ~/.local/share/icons/hicolor/48x48/apps/
systemctl --user restart plasma-plasmashell; sleep 6; pgrep -x plasmashell >/dev/null'
        on_vm "$in_session
options=$options variant=$1"'
# The signal is for KWin 6.3, which does not watch the file; the settings window sends it too.
layout() { kwriteconfig6 --notify --file kxkbrc --group Layout --key "$1" "$2"
dbus-send --session --type=signal /Layouts org.kde.keyboard.reloadConfig; }
layout Use true; layout ResetOldOptions true; layout LayoutList us,ru; layout Options "$options"; sleep 2
switcher="KDE Keyboard Layout Switcher"
keys() { # name, number of the keys
    busctl --user --auto-start=no call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel setForeignShortcutKeys "asa(ai)" 4 "$switcher" "$1" \
        "Keyboard Layout Switcher" "$1" 1 4 "$2" 0 0 0
}
if [ "$variant" = shortcut ]; then
    # The one of a layout does not exist before it is set; the settings window registers it. KWin takes it over with the layouts.
    russian="Switch keyboard layout to Russian"
    busctl --user --auto-start=no call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel doRegister as 4 "$switcher" "$russian" \
        "Keyboard Layout Switcher" "$russian"
    keys "Switch to Next Keyboard Layout" $((0x05000020)); keys "$russian" $((0x18000039))      # Ctrl+Shift, Meta+Alt+9
    layout LayoutList us; layout LayoutList us,ru; sleep 2
fi
echo "KWin: $(busctl --user --auto-start=no --json=short call org.kde.keyboard /Layouts org.kde.KeyboardLayouts getLayoutsList)"
echo "options: $(kreadconfig6 --file kxkbrc --group Layout --key Options)"
grep -A 6 -F "[$switcher]" ~/.config/kglobalshortcutsrc'
        ;;
    setup)
        on_vm "cat >$script" <"${1:-$local_script}"
        on_vm "$in_session
bash $script"
        ;;
    nosession)
        on_vm "cat >$script" <"${1:-$local_script}"
        # The user manager ends with the last session, so the session variables are really gone.
        # Where Plasma runs as services of a user manager that stays, as on Fedora and openSUSE, they are stopped too.
        on_vm 'export XDG_RUNTIME_DIR=/run/user/$(id -u); sudo systemctl stop display-manager; sleep 3
systemctl --user stop graphical-session.target plasma-plasmashell.service plasma-kwin_wayland.service 2>/dev/null
for _ in $(seq 40); do pgrep -u "$(id -u)" -x "plasmashell|kwin_wayland" >/dev/null || break; sleep 0.5; done
pgrep -u "$(id -u)" -ax "plasmashell|kwin_wayland|fcitx5" && { echo "the session did not end" >&2; exit 1; }
env -u DISPLAY -u WAYLAND_DISPLAY -u XDG_SESSION_TYPE bash '"$script"'; result=$?
sudo systemctl start display-manager
for _ in $(seq 120); do pgrep -u "$(id -u)" -x plasmashell >/dev/null && break; sleep 0.5; done; sleep 8; exit $result'
        ;;
    again)
        on_vm "$in_session
kind=${1:-same}"'
set -o pipefail
process() { echo "Fcitx5: $(pgrep -x fcitx5 | xargs) under $(ps -o comm= -p "$(ps -o ppid= -p "$(pgrep -xo fcitx5)" | tr -d " ")")"; }
backups() { ls -d ~/.config/fcitx5-setup-backup-* 2>/dev/null; }
under=kwin_wayland; [ "$XDG_SESSION_TYPE" != x11 ] || under=
before=$(process) backups=$(backups) name="Second run in a live session changes nothing"
[ "$kind" != punto ] || name="Another run loads Punto"
bash '"$script"' | tail -n 12 || { echo "FAIL: $name, the script failed"; exit 1; }
after=$(process); echo "$after"; now=same; [ "$before" = "$after" ] || now=punto
[ "$now" = "$kind" ] && [ "$backups" = "$(backups)" ] && [ "$(pgrep -xc fcitx5)" = 1 ] && [[ $after == *"under $under"* ]] && echo "PASS: $name" && exit 0
echo "FAIL: $name, before: $before"; ls -d ~/.config/fcitx5-setup-backup-*; exit 1'
        ;;
    login) login ;;
    x11)
        [ "$distro" != ubuntu ] || on_vm 'sudo apt-get install -y plasma-session-x11'
        on_vm 'ls /usr/share/xsessions
printf "[Autologin]\nSession=plasmax11\n" | sudo tee /etc/sddm.conf.d/zzz-x11.conf >/dev/null'
        login
        on_vm "$in_session"'
echo "session: $XDG_SESSION_TYPE"; [ "$XDG_SESSION_TYPE" = x11 ]'
        ;;
    logins)
        good=0 count=${1:-10}
        for ((i = 1; i <= count; i++)); do
            login
            if check session; then good=$((good + 1)); fi
        done
        echo "Fcitx5 runs after login: $good of $count logins"
        [ "$good" -eq "$count" ]
        ;;
    punto)
        on_vm 'rm -rf ~/punto-packages; mkdir ~/punto-packages'
        for file in "$@"; do on_vm "cat >~/punto-packages/$(basename "$file")" <"$file"; done
        case $distro in
            ubuntu | debian) on_vm 'sudo apt-get install -y ~/punto-packages/*.deb' ;;
            fedora) on_vm 'sudo dnf install -y ~/punto-packages/*.rpm' ;;
            opensuse) on_vm 'sudo zypper --non-interactive install --allow-unsigned-rpm ~/punto-packages/*.rpm' ;;
            *) on_vm 'sudo pacman -U --noconfirm ~/punto-packages/*.pkg.tar.zst' ;;
        esac
        ;;
    check)
        [ $# -gt 0 ] || set -- session hotkeys convert
        check "$@"
        ;;
    replace)
        on_vm "$in_session"'
echo "before: $(pgrep -x fcitx5 | xargs)"
(setsid fcitx5 -r >/tmp/fcitx5-r.log 2>&1 </dev/null &); sleep 6
for pid in $(pgrep -x fcitx5); do echo "after: $pid, parent: $(ps -o comm= -p "$(ps -o ppid= -p "$pid" | tr -d " ")")"; done
tail -n 3 /tmp/fcitx5-r.log'
        ;;
    shots)
        mkdir -p "${1:?folder}"
        on_vm 'tar -c -C ~/shots .' | tar -x -C "$1"
        ;;
    *) usage ;;
esac
