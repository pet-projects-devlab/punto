#!/bin/bash
# Live checks of setup/fcitx5-setup-<distro>-hyprland.sh in a Hyprland session on another machine, normally a VM: they change its settings,
# type into programs and end the session.
#
# PUNTO_HYPRLAND_SSH is the command that reaches the machine, e.g. "ssh user@vm". Needed there: the distribution, sudo without password, the
# login manager of Plasma or SDDM with an automatic login in /etc/plasmalogin.conf.d/*.conf or /etc/sddm.conf.d/*.conf ("Session=" and
# "Relogin=true"), a user that may write to /dev/uinput, and on Debian the backports.
#
# Usage, from the checkout root; DISTRO is ubuntu, debian, fedora, opensuse, arch or manjaro:
#   tools/live/hyprland-setup.sh DISTRO prepare         install Hyprland, uwsm, Waybar and the programs of the checks; the example
#                                                       configuration of Hyprland with Waybar in its start; then log in to the plain session
#   tools/live/hyprland-setup.sh DISTRO setup [FILE]    copy the script (or FILE) there and run it in the session, as a user does it
#   tools/live/hyprland-setup.sh DISTRO again [punto]   run it once more: the same processes, no new backup folder; with "punto", after the
#                                                       packages were installed: a new Fcitx5 process and the tray program, no new backup folder
#   tools/live/hyprland-setup.sh DISTRO login [KIND]    log out and in; KIND is the name of a session, such as hyprland, hyprland-uwsm, plasma or
#                                                       plasmax11 (default: as before)
#   tools/live/hyprland-setup.sh DISTRO restart [KIND]  restart the machine into this session; surer than a logout of Plasma, which may hang
#   tools/live/hyprland-setup.sh DISTRO logins N [KIND [PAUSE]]
#                                                       N times log out and at once in again, each time with the check "session" and, when Punto is
#                                                       installed, "first" after PAUSE seconds (default: none)
#   tools/live/hyprland-setup.sh DISTRO killed [KIND]   the same once, after Hyprland was killed instead of a logout. Run `restart` before,
#                                                       otherwise the login manager may start neither a session nor a greeter, also without the script
#   tools/live/hyprland-setup.sh DISTRO hook on|off     start fcitx5 and punto in the configuration of Hyprland too
#   tools/live/hyprland-setup.sh DISTRO format lua|conf use the example configuration in this format
#   tools/live/hyprland-setup.sh DISTRO punto FILE...   install the packages of Punto
#   tools/live/hyprland-setup.sh DISTRO check part...   parts of hyprland-check.py, which lists them
#   tools/live/hyprland-setup.sh DISTRO shots FOLDER    copy the screenshots of the checks
set -euo pipefail

usage() { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0" >&2; exit 2; }
[ $# -ge 2 ] || usage
read -ra remote <<<"${PUNTO_HYPRLAND_SSH:?the ssh command that reaches the Hyprland machine}"
distro=$1 command=$2
shift 2
script=fcitx5-setup-$distro-hyprland.sh
here=$(dirname "$0")

# What every distribution calls the packages, and how they are installed.
common="hyprland uwsm foot waybar grim kate"
case $distro in
    debian) install="sudo apt-get update -qq; sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -t trixie-backports hyprland uwsm &&
        sudo DEBIAN_FRONTEND=noninteractive apt-get install -y $common firefox-esr chromium python3-evdev" punto="sudo apt-get install -y" ;;
    ubuntu) install="sudo apt-get update -qq; sudo DEBIAN_FRONTEND=noninteractive apt-get install -y $common python3-evdev" punto="sudo apt-get install -y" ;;
    fedora) install="sudo dnf copr enable -y sdegler/hyprland &&
        sudo dnf install -y --disablerepo=fedora-cisco-openh264 $common firefox chromium python3-evdev" punto="sudo dnf install -y --disablerepo=fedora-cisco-openh264" ;;
    opensuse) install="sudo zypper -n install $common MozillaFirefox chromium python3-evdev" punto="sudo zypper -n install --allow-unsigned-rpm" ;;
    arch) install="sudo pacman -Syu --needed --noconfirm $common firefox chromium electron python-evdev" punto="sudo pacman -U --noconfirm" ;;
    manjaro) install="sudo pacman -Syu --needed --noconfirm $common firefox chromium python-evdev" punto="sudo pacman -U --noconfirm" ;;
    *) usage ;;
esac

# The functions that run on the machine.
functions='
export XDG_RUNTIME_DIR=/run/user/$(id -u); export DBUS_SESSION_BUS_ADDRESS=unix:path=$XDG_RUNTIME_DIR/bus
desktop() { pgrep -xo -u "$(id -u)" "Hyprland|plasmashell"; }

# Commands started over ssh do not have the environment of the graphical session, and the systemd user manager has only a part of it:
# without XDG_SESSION_TYPE Chromium runs as an X11 program. So it is taken from Waybar, which Hyprland started like any other program.
in_session() {
    local bar line
    bar=$(pgrep -xo -u "$(id -u)" "waybar|plasmashell") || { echo "no Waybar and no Plasma" >&2; return 1; }
    while IFS= read -r -d "" line; do case $line in
        WAYLAND_DISPLAY=*|DISPLAY=*|XAUTHORITY=*|XDG_*=*|*_IM_MODULE*=*|QT_*=*|GTK_*=*|XMODIFIERS=*|LANG=*|HYPRLAND_INSTANCE_SIGNATURE=*) export "$line" ;;
    esac; done <"/proc/$bar/environ"
}

# Ends the session as a user does it; the login manager starts the next one at once.
log_out() {
    if ! pgrep -x Hyprland >/dev/null; then
        sleep 5     # Plasma hangs when it is asked while it still starts
        timeout 5 busctl --user call org.kde.Shutdown /Shutdown org.kde.Shutdown logout >/dev/null 2>&1
    elif systemctl --user -q is-active "wayland-wm@*.service"; then uwsm stop >/dev/null 2>&1
    else
        in_session
        # The first is the form of the Lua configuration.
        hyprctl dispatch "hl.dsp.exit()" >/dev/null 2>&1; sleep 0.3
        [ "$(desktop)" != "$1" ] || hyprctl dispatch exit >/dev/null 2>&1
    fi
}
next_session() { [ -z "$1" ] || sudo sed -i "s/^Session=.*/Session=$1/" $(ls /etc/plasmalogin.conf.d/*.conf /etc/sddm.conf.d/*.conf 2>/dev/null); }
login() { # kind or nothing, "killed" or nothing
    local old new
    next_session "$1"
    old=$(desktop)
    # start-hyprland of the newer versions would start a killed Hyprland again, without the configuration of the user.
    if [ "${2:-}" = killed ]; then pkill -KILL -x "start-hyprland|Hyprland"; else log_out "$old"; fi
    for _ in $(seq 100); do new=$(desktop) && [ "$new" != "$old" ] && break; sleep 0.2; done
    [ -n "$new" ] && [ "$new" != "$old" ] || { echo "the session did not start" >&2; return 1; }
    programs_run
}
programs_run() { # the ones that the login has to start; the checks say what is missing
    for _ in $(seq 50); do
        pgrep -x "waybar|plasmashell" >/dev/null && pgrep -x fcitx5 >/dev/null && { [ ! -x /usr/bin/punto ] || pgrep -x punto >/dev/null; } && return 0
        sleep 0.2
    done
}
logins() { # number, kind, pause, "killed" or nothing
    local i good=0 parts="session"
    [ ! -x /usr/bin/punto ] || parts="session first/$3"
    for i in $(seq "$1"); do
        login "$2" "${4:-}" || continue
        if (in_session && timeout 60 python3 /tmp/hyprland-check.py $parts); then good=$((good + 1)); fi
    done
    echo "$(date +%T) logins with one Fcitx5${parts#session}: $good of $1 (${2:-the same kind})"
    [ "$good" -eq "$1" ]
}
format() { # lua or conf
    local example
    example=$(find /usr/share/hypr /usr/share/doc/hyprland* -name "hyprland.$1*" 2>/dev/null | head -n 1)
    if [ -z "$example" ]; then      # Debian has only the one in Lua; what the checks need is this
        [ "$1" = conf ] || { echo "no example hyprland.$1" >&2; return 1; }
        example=/tmp/hyprland.conf
        printf "monitor = ,preferred,auto,auto\ninput {\n    kb_layout = us\n}\nbind = SUPER, Q, exec, foot\n" >$example
    fi
    mkdir -p ~/.config/hypr; rm -f ~/.config/hypr/hyprland.{lua,conf}
    case $example in *.gz) zcat "$example" ;; *) cat "$example" ;; esac | sed "s/\"kitty\"/\"foot\"/; s/= kitty/= foot/" >~/.config/hypr/hyprland.$1
    if [ "$1" = lua ]; then cat >>~/.config/hypr/hyprland.lua <<END

hl.config({ animations = { enabled = false }, misc = { disable_splash_rendering = true } })
hl.on("hyprland.start", function ()
  hl.exec_cmd("waybar")
end)
END
    else printf "\nanimations:enabled = false\nmisc:disable_splash_rendering = true\nexec-once = waybar\n" >>~/.config/hypr/hyprland.conf; fi
}
hook() { # on or off
    sed -i "/hl.exec_cmd(\"\(fcitx5 -d\|punto\)\")/d; /^exec-once = \(fcitx5 -d\|punto\)$/d" ~/.config/hypr/hyprland.*
    [ "$1" = on ] || return 0
    sed -i "s/^  hl.exec_cmd(\"waybar\")/&\n  hl.exec_cmd(\"fcitx5 -d\")\n  hl.exec_cmd(\"punto\")/; s/^exec-once = waybar$/&\nexec-once = fcitx5 -d\nexec-once = punto/" ~/.config/hypr/hyprland.*
    grep -nE "fcitx5 -d|(\"| )punto(\"|$)" ~/.config/hypr/hyprland.*
}
again() { # same or punto, script
    local before after backups now=same name="Second Hyprland run changes nothing"
    processes() { echo "Fcitx5 $(pgrep -x fcitx5 | xargs), Punto $(pgrep -x punto | xargs)"; }
    folders() { ls -d ~/.config/fcitx5-setup-backup-* 2>/dev/null; }
    [ "$1" != punto ] || name="Punto is loaded by another Hyprland run"
    before=$(processes) backups=$(folders)
    in_session; set -o pipefail
    bash "$2" | tail -n 9 || { echo "FAIL: $name, the script failed"; return 1; }
    after=$(processes); echo "$before -> $after"; [ "$before" = "$after" ] || now=punto
    [ "$now" = "$1" ] && [ "$backups" = "$(folders)" ] && [ "$(pgrep -xc fcitx5)" = 1 ] &&
        { [ "$1" = same ] || [ "$(pgrep -xc punto)" = 1 ]; } && echo "PASS: $name" && return 0
    echo "FAIL: $name"; return 1
}
'
on_vm() { "${remote[@]}" "$functions$*"; }
copy_check() { "${remote[@]}" 'cat >/tmp/hyprland-check.py' <"$here/hyprland-check.py"; }

case $command in
    prepare)
        on_vm "{ $install; } >/tmp/prepare.log 2>&1 || { tail -n 20 /tmp/prepare.log; exit 1; }
if [ -e /usr/share/hypr/hyprland.lua ]; then format lua; else format conf; fi
Hyprland --version | head -n 1; foot --version | head -n 1; ls /usr/share/wayland-sessions | xargs; login hyprland"
        ;;
    setup)
        "${remote[@]}" "cat >$script" <"${1:-$here/../../setup/$script}"
        on_vm "in_session; bash $script"
        ;;
    again) on_vm "again ${1:-same} $script" ;;
    login) on_vm "login '${1:-}'" ;;
    restart)
        old=$(on_vm 'cat /proc/sys/kernel/random/boot_id')
        on_vm "next_session '${1:-}'; sudo systemctl reboot" || true
        for _ in $(seq 60); do
            sleep 1
            new=$(on_vm 'pgrep -x "waybar|plasmashell" >/dev/null && cat /proc/sys/kernel/random/boot_id' 2>/dev/null) && [ -n "$new" ] && [ "$new" != "$old" ] && break
            new=
        done
        [ -n "${new:-}" ] || { echo "the session did not start" >&2; exit 1; }
        on_vm programs_run
        ;;
    logins) copy_check; on_vm "logins ${1:?number of logins} '${2:-}' ${3:-0}" ;;
    killed) copy_check; on_vm "logins 1 '${1:-}' 0 killed" ;;
    hook) on_vm "hook ${1:?on or off}" ;;
    format) on_vm "format ${1:?lua or conf}" ;;
    punto)
        tar -c -C "$(dirname "${1:?file}")" "${@##*/}" | "${remote[@]}" 'rm -rf ~/punto-packages; mkdir ~/punto-packages; tar -x -C ~/punto-packages'
        on_vm "$punto ~/punto-packages/*"
        ;;
    check)
        [ $# -gt 0 ] || usage
        copy_check
        on_vm "in_session && python3 /tmp/hyprland-check.py $*"
        ;;
    shots)
        mkdir -p "${1:?folder}"
        "${remote[@]}" 'tar -c -C ~/shots .' | tar -x -C "$1"
        ;;
    *) usage ;;
esac
