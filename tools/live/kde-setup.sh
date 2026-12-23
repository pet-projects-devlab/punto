#!/bin/bash
# Live checks of the setup scripts (setup/fcitx5-setup-<distro>.sh) in a KDE Plasma session on another machine, normally a VM: they change its
# settings, type into Kate and restart the session.
#
# PUNTO_KDE_SSH is the command that reaches the machine, e.g. "ssh user@vm". Needed there: sudo without password,
# automatic login to Plasma, Kate, Spectacle, python3-evdev and a user that may write to /dev/uinput.
#
# Usage, from the checkout root; DISTRO is ubuntu, fedora, opensuse, arch or manjaro:
#   tools/live/kde-setup.sh DISTRO setup          copy the script there and run it in the session, as a user does it
#   tools/live/kde-setup.sh DISTRO again          run it a second time: the same Fcitx5 process, no new backup folder
#   tools/live/kde-setup.sh DISTRO login          log out and in
#   tools/live/kde-setup.sh ubuntu x11            install the Plasma X11 session, use it for the automatic login (SDDM), log in again
#   tools/live/kde-setup.sh DISTRO logins [N]     N times (10) log out and in, each time with the check "session"
#   tools/live/kde-setup.sh DISTRO punto FILE...  install the packages of Punto; then log in again
#   tools/live/kde-setup.sh DISTRO check [part...]  parts of kde-check.py: session hotkeys convert (default: all)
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
    setup)
        on_vm "cat >$script" <"$local_script"
        on_vm "$in_session
bash $script"
        ;;
    again)
        on_vm "$in_session"'
set -o pipefail
now() { echo "Fcitx5: $(pgrep -x fcitx5 | xargs) under $(ps -o comm= -p "$(ps -o ppid= -p "$(pgrep -xo fcitx5)" | tr -d " ")")"
ls -d ~/.config/fcitx5-setup-backup-* 2>/dev/null; }
under=kwin_wayland; [ "$XDG_SESSION_TYPE" != x11 ] || under=
before=$(now)
bash '"$script"' | tail -n 12 || { echo "FAIL: Second run in a live session changes nothing, the script failed"; exit 1; }
after=$(now); echo "$after"
[ "$before" = "$after" ] && [ "$(pgrep -xc fcitx5)" = 1 ] && [[ $after == *"under $under"* ]] && echo "PASS: Second run in a live session changes nothing" && exit 0
echo "FAIL: Second run in a live session changes nothing, before: $before"; exit 1'
        ;;
    login) login ;;
    x11)
        on_vm 'sudo apt-get install -y plasma-session-x11 && ls /usr/share/xsessions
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
            ubuntu) on_vm 'sudo apt-get install -y ~/punto-packages/*.deb' ;;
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
