#!/bin/bash
# Live checks of setup/fcitx5-setup-arch-hyprland.sh in a Hyprland session on another machine, normally a VM: they change its settings,
# type into programs and restart the session.
#
# PUNTO_HYPRLAND_SSH is the command that reaches the machine, e.g. "ssh user@vm". Needed there: Arch Linux, sudo without password, the
# login manager of Plasma with an automatic login in /etc/plasmalogin.conf.d/*.conf ("Session=" and "Relogin=true"), and a user that
# may write to /dev/uinput.
#
# Usage, from the checkout root:
#   tools/live/hyprland-setup.sh prepare          install Hyprland, Waybar and the programs of the checks; the example configuration of
#                                                 Hyprland with Waybar in its start; then log in to the plain session
#   tools/live/hyprland-setup.sh setup [FILE]     copy the script (or FILE) there and run it in the session, as a user does it
#   tools/live/hyprland-setup.sh again [punto]    run it once more: the same processes, no new backup folder; with "punto", after the
#                                                 packages were installed: a new Fcitx5 process and the tray program, no new backup folder
#   tools/live/hyprland-setup.sh login [KIND]     log out and in; KIND is hyprland, hyprland-uwsm or plasma (default: as before)
#   tools/live/hyprland-setup.sh logins N [KIND]  N times log out and in, each time with the check "session"
#   tools/live/hyprland-setup.sh hook on|off      start fcitx5 and punto in the configuration of Hyprland too
#   tools/live/hyprland-setup.sh punto FILE...    install the packages of Punto
#   tools/live/hyprland-setup.sh check part...    parts of hyprland-check.py, which lists them
#   tools/live/hyprland-setup.sh shots FOLDER     copy the screenshots of the checks
set -euo pipefail

read -ra remote <<<"${PUNTO_HYPRLAND_SSH:?the ssh command that reaches the Hyprland machine}"
on_vm() { "${remote[@]}" "$@"; }
usage() { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0" >&2; exit 2; }
script=fcitx5-setup-arch-hyprland.sh
here=$(dirname "$0")

# Commands started over ssh do not have the environment of the graphical session, and the systemd user manager has only a part of it:
# without XDG_SESSION_TYPE Chromium runs as an X11 program. So it is taken from Waybar, which Hyprland started like any other program.
in_session='export XDG_RUNTIME_DIR=/run/user/$(id -u); export DBUS_SESSION_BUS_ADDRESS=unix:path=$XDG_RUNTIME_DIR/bus
bar=$(pgrep -xo -u "$(id -u)" waybar) || { echo "Waybar does not run" >&2; exit 1; }
while IFS= read -r -d "" line; do case $line in WAYLAND_DISPLAY=*|DISPLAY=*|XDG_*=*|QT_*=*|GTK_*=*|XMODIFIERS=*|LANG=*|HYPRLAND_INSTANCE_SIGNATURE=*)
export "$line";; esac; done <"/proc/$bar/environ"'

login() { # kind or nothing
    on_vm "kind=${1:-}"'
old=$(pgrep -xo "Hyprland|plasmashell" || true)
[ -z "$kind" ] || sudo sed -i "s/^Session=.*/Session=$kind/" /etc/plasmalogin.conf.d/*.conf
systemctl --user daemon-reload      # the user manager lives on while this connection does; a real login starts a new one
sudo systemctl reset-failed plasmalogin; sudo systemctl restart plasmalogin
for _ in $(seq 200); do new=$(pgrep -xo "Hyprland|plasmashell") && [ "$new" != "$old" ] && break; sleep 0.2; done
[ -n "$new" ] && [ "$new" != "$old" ] || { echo "the session did not start" >&2; exit 1; }
for _ in $(seq 25); do pgrep -x fcitx5 >/dev/null && break; sleep 0.2; done
sleep 4'
}

check() {
    on_vm 'cat >/tmp/hyprland-check.py' <"$here/hyprland-check.py"
    on_vm "$in_session
python3 /tmp/hyprland-check.py $*"
}

[ $# -ge 1 ] || usage
command=$1
shift
case $command in
    prepare)
        on_vm 'sudo pacman -Syu --needed --noconfirm hyprland uwsm foot waybar grim kate firefox chromium electron python-evdev >/dev/null 2>&1
mkdir -p ~/.config/hypr
sed "s/\"kitty\"/\"foot\"/; s/enabled = true,\( *-- anim\)/enabled = false,\1/" /usr/share/hypr/hyprland.lua >~/.config/hypr/hyprland.lua
cat >>~/.config/hypr/hyprland.lua <<EOF

hl.config({ animations = { enabled = false }, misc = { disable_splash_rendering = true } })
hl.on("hyprland.start", function ()
  hl.exec_cmd("waybar")
end)
EOF
pacman -Q hyprland uwsm waybar kate firefox chromium electron | xargs'
        login hyprland
        ;;
    setup)
        on_vm "cat >$script" <"${1:-$here/../../setup/$script}"
        on_vm "$in_session
bash $script"
        ;;
    again)
        on_vm "$in_session
kind=${1:-same}"'
set -o pipefail
processes() { echo "Fcitx5 $(pgrep -x fcitx5 | xargs), Punto $(pgrep -x punto | xargs)"; }
backups() { ls -d ~/.config/fcitx5-setup-backup-* 2>/dev/null; }
before=$(processes) backups=$(backups) name="Second Hyprland run changes nothing"
[ "$kind" != punto ] || name="Punto is loaded by another Hyprland run"
bash '"$script"' | tail -n 9 || { echo "FAIL: $name, the script failed"; exit 1; }
after=$(processes); echo "$before -> $after"; now=same; [ "$before" = "$after" ] || now=punto
[ "$now" = "$kind" ] && [ "$backups" = "$(backups)" ] && [ "$(pgrep -xc fcitx5)" = 1 ] &&
    { [ "$kind" = same ] || [ "$(pgrep -xc punto)" = 1 ]; } && echo "PASS: $name" && exit 0
echo "FAIL: $name"; exit 1'
        ;;
    login) login "${1:-}" ;;
    logins)
        good=0 count=${1:?number of logins}
        for ((i = 1; i <= count; i++)); do
            login "${2:-}"
            if check session; then good=$((good + 1)); fi
        done
        echo "One Fcitx5 after a Hyprland login: $good of $count logins (${2:-the same kind})"
        [ "$good" -eq "$count" ]
        ;;
    hook)
        on_vm 'sed -i "/hl.exec_cmd(\"\(fcitx5 -d\|punto\)\")/d" ~/.config/hypr/hyprland.lua'
        [ "${1:-}" = off ] || on_vm 'sed -i "s/^  hl.exec_cmd(\"waybar\")/&\n  hl.exec_cmd(\"fcitx5 -d\")\n  hl.exec_cmd(\"punto\")/" ~/.config/hypr/hyprland.lua
grep -c "exec_cmd(\"\(fcitx5 -d\|punto\)\")" ~/.config/hypr/hyprland.lua'
        ;;
    punto)
        on_vm 'rm -rf ~/punto-packages; mkdir ~/punto-packages'
        for file in "$@"; do on_vm "cat >~/punto-packages/$(basename "$file")" <"$file"; done
        on_vm 'sudo pacman -U --noconfirm ~/punto-packages/*.pkg.tar.zst'
        ;;
    check)
        [ $# -gt 0 ] || usage
        check "$@"
        ;;
    shots)
        mkdir -p "${1:?folder}"
        on_vm 'tar -c -C ~/shots .' | tar -x -C "$1"
        ;;
    *) usage ;;
esac
