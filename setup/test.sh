#!/usr/bin/env bash
# Tests of the setup scripts: every script runs in a clean container of its distribution, without a desktop session.
#
# Usage: setup/test.sh <name>|all, where name is ubuntu, debian, fedora, opensuse, arch or manjaro, or one of them with -hyprland
#
# The scenarios of the scripts for Hyprland are in setup/tests/hyprland.sh, those of one distribution in setup/tests/hyprland-<distro>.sh. Their
# parts run at the same time, each in its own container; "setup/test.sh <name>-hyprland PART..." runs only these, see PARTS below.
#
# PUNTO_TEST_CPUS is the number of processors for one target; without it a target gets its share of all but two.
#
# Needs podman. Only the one script is copied to the home folder of the user `tester`, who has sudo without a password.
# Every check prints "PASS: <scenario>" or "FAIL: <scenario>"; any FAIL makes the exit code non-zero. `all` tests the
# distributions at the same time and keeps one log for each in build/setup-tests/.
set -euo pipefail

readonly SYSTEMS=(ubuntu debian fedora opensuse arch manjaro)
readonly DISTROS=("${SYSTEMS[@]}" "${SYSTEMS[@]/%/-hyprland}")
here=$(cd "$(dirname "$0")" && pwd)

# ------------------------------------------------------------------------------------------------ outside: the containers

usage() {
    echo "Usage: $(basename "$0") <${DISTROS[*]} all>" >&2
    exit 2
}

# The image of the distribution with its packages up to date and with what every KDE Plasma installation has, or with Hyprland.
containerfile() { # name
    local user='RUN useradd -m tester && echo "tester ALL=(ALL) NOPASSWD:ALL" >/etc/sudoers.d/tester && chmod 440 /etc/sudoers.d/tester'
    local system=${1%-hyprland}
    case $system in
        ubuntu) echo 'FROM docker.io/library/ubuntu:26.04' ;;
        debian) echo 'FROM docker.io/library/debian:13' ;;
        fedora) echo 'FROM registry.fedoraproject.org/fedora:45' ;;
        opensuse) echo 'FROM registry.opensuse.org/opensuse/tumbleweed:latest' ;;
        arch) echo 'FROM docker.io/library/archlinux:latest' ;;
        manjaro) echo 'FROM docker.io/manjarolinux/base:latest' ;;
    esac
    # A new day gets new packages, a second run on the same day uses the cache.
    echo 'ARG DAY'
    case $1 in
        ubuntu | debian)
            echo 'RUN echo $DAY && apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y sudo libkf6config-bin systemd procps'
            # im-config logs with systemd-cat, which fails without the journal of a running system.
            echo 'RUN rm /usr/bin/systemd-cat'
            ;;
        ubuntu-hyprland)
            echo 'RUN echo $DAY && apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y sudo systemd procps hyprland'
            echo 'RUN rm /usr/bin/systemd-cat'
            ;;
        debian-hyprland)
            echo 'RUN echo "deb http://deb.debian.org/debian trixie-backports main" >/etc/apt/sources.list.d/backports.list'
            echo 'RUN echo $DAY && apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y sudo systemd procps'
            echo 'RUN DEBIAN_FRONTEND=noninteractive apt-get install -y -t trixie-backports hyprland && rm /usr/bin/systemd-cat'
            ;;
        fedora*)
            # The mirrors of this repository often fail in containers; nothing here needs it.
            echo 'RUN echo $DAY && sed -i "s/^enabled=1/enabled=0/" /usr/share/dnf5/repos.d/fedora-cisco-openh264.repo'
            case $1 in
                fedora) echo 'RUN dnf install -y sudo kf6-kconfig systemd procps-ng gawk findutils diffutils' ;;
                *) echo 'RUN dnf install -y sudo systemd procps-ng gawk findutils diffutils "dnf5-command(copr)" && dnf copr enable -y sdegler/hyprland && dnf install -y hyprland' ;;
            esac
            ;;
        opensuse*) echo "RUN echo \$DAY && zypper -n refresh && zypper -n dup && zypper -n install sudo $([[ $1 == *-hyprland ]] && echo hyprland || echo kf6-kconfig) systemd procps gawk findutils diffutils shadow" ;;
        manjaro*)
            # The image is months old: its keyring must come first.
            echo 'RUN echo $DAY && pacman -Sy --noconfirm archlinux-keyring manjaro-keyring && pacman-key --populate && pacman -Su --noconfirm'
            echo "RUN pacman -S --needed --noconfirm sudo $([[ $1 == *-hyprland ]] && echo hyprland || echo kconfig) procps-ng gawk diffutils"
            ;;
        arch*) echo "RUN echo \$DAY && pacman -Syu --noconfirm && pacman -S --needed --noconfirm sudo $([[ $1 == *-hyprland ]] && echo hyprland || echo kconfig) procps-ng gawk diffutils" ;;
    esac
    echo "$user"
}

# Processors for one target; the parts of it that run at the same time share them.
cpus=${PUNTO_TEST_CPUS:-$(($(nproc) > 3 ? $(nproc) - 2 : 1))}

new_container() { # image, how many run at the same time
    podman run -d --rm --init --cpus "$(awk "BEGIN { printf \"%.2f\", $cpus / $2 }")" "$1" sleep 1800
}

test_distro() { # name, parts
    local name=$1 script=$here/fcitx5-setup-$1.sh image=localhost/punto-setup-test:$1 container status=0
    [[ -f $script ]] || { echo "FAIL: Script works as a single file ($(basename "$script") is missing)"; return 1; }
    containerfile "$name" | podman build -q --cpu-period 100000 --cpu-quota "$((cpus * 100000))" --build-arg "DAY=$(date +%F)" -t "$image" -f - "$here/tests" >/dev/null
    container=$(new_container "$image" 1)
    podman cp "$script" "$container:/home/tester/"
    podman cp "$here/test.sh" "$container:/root/test.sh"
    if [[ $name == *-hyprland ]]; then
        podman cp "$here/tests/hyprland.sh" "$container:/root/hyprland.sh"
        podman cp "$here/tests/hyprland-${name%-hyprland}.sh" "$container:/root/hyprland-distro.sh"
        [[ $name != debian-* ]] || podman cp "$here/src/debian.sh" "$container:/root/kde-xinputrc"
        test_parts "$name" "$container" "$image-ready" "${@:2}" || status=1
    else
        podman exec "$container" bash /root/test.sh --inside "$name" || status=1
    fi
    podman kill "$container" >/dev/null
    return "$status"
}

# The first part installs the packages; every other part starts from the state after it, in a container of its own.
readonly PARTS=(files copies session punto keyboard variables bindings formats start own)
test_parts() { # name, container, image for the state after the first part, parts
    local part logs status=0 parts=("${@:4}")
    [[ ${#parts[@]} -gt 0 ]] || parts=("${PARTS[@]}")
    local -A containers=() pids=()
    podman exec "$2" bash /root/test.sh --inside "$1" first || status=1
    podman commit -q "$2" "$3" >/dev/null
    logs=$(mktemp -d)
    for part in "${parts[@]}"; do
        containers[$part]=$(new_container "$3" "${#parts[@]}")
        podman exec "${containers[$part]}" bash /root/test.sh --inside "$1" "$part" >"$logs/$part" 2>&1 &
        pids[$part]=$!
    done
    for part in "${parts[@]}"; do
        wait "${pids[$part]}" || status=1
        podman kill "${containers[$part]}" >/dev/null
        grep -vx "end of $part" "$logs/$part" || true
        grep -qx "end of $part" "$logs/$part" || { echo "FAIL: the part $part stopped before its end"; status=1; }
    done
    rm -rf "$logs"
    podman rmi -f "$3" >/dev/null
    return "$status"
}

# ------------------------------------------------------------------------------------------------- inside: the scenarios

pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; failed=1; }

# check SCENARIO: reports the scenario; `problems` collects what the lines before it found wrong.
problems=()
problem() { problems+=("$*"); }
check() {
    if [[ ${#problems[@]} -eq 0 ]]; then pass "$1"; else
        fail "$1"
        printf '    %s\n' "${problems[@]}"
        [[ ! -s /tmp/out ]] || sed 's/^/    | /' /tmp/out | tail -n 25
    fi
    problems=()
}
want() { "$@" >/dev/null 2>&1 || problem "not true: $*"; }
want_not() { ! "$@" >/dev/null 2>&1 || problem "true, but should not be: $*"; }
says() { grep -qiF -- "$1" /tmp/out || problem "the output does not say: $1"; }
says_not() { ! grep -qiF -- "$1" /tmp/out || problem "the output says: $1"; }

# run [VAR=value...]: the script as tester, in the home folder $home. Its output is in /tmp/out, its exit code in $code.
run() {
    code=0
    (cd / && sudo -u tester env -i "HOME=$home" USER=tester LANG=C.UTF-8 PATH=/usr/local/bin:/usr/bin:/bin "$@" \
        bash "/home/tester/$script") >/tmp/out 2>&1 </dev/null || code=$?
}
exits() { [[ $code -eq $1 ]] || problem "exit code $code instead of $1"; }
fails() { [[ $code -ne 0 ]] || problem "exit code 0"; }
new_home() { home=$1; install -d -o tester -g "$(id -gn tester)" "$home"; }
as_tester() { sudo -u tester env -i "HOME=$home" LANG=C.UTF-8 PATH=/usr/bin:/bin "$@"; }
# A home folder where everything is set up already: a copy of the first one.
ready_home() { # name
    local unit=.config/systemd/user/fcitx5-layout-osd.service
    new_home "/home/tester/$1"
    cp -a /home/tester/.config /home/tester/.local "$home/"; [[ ! -e /home/tester/.xinputrc ]] || cp -a /home/tester/.xinputrc "$home/"
    ln -sfn "$home/$unit" "$home/.config/systemd/user/graphical-session.target.wants/fcitx5-layout-osd.service"
}
put_file() { as_tester mkdir -p "$(dirname "$1")" </dev/null; as_tester tee "$1" >/dev/null; }

packages() {
    case $distro in
        ubuntu* | debian*) dpkg-query -W ;;
        arch* | manjaro*) pacman -Q ;;
        *) rpm -qa | sort ;;
    esac
}
installed() {
    case $distro in
        ubuntu* | debian*) [[ $(dpkg-query -W -f '${Status}' "$1" 2>/dev/null) == 'install ok installed' ]] ;;
        arch* | manjaro*) pacman -Q "$1" ;;
        *) rpm -q "$1" ;;
    esac
}
# Everything in a folder: names, kinds, link targets and contents.
state() { (cd "$1" && find . -printf '%P %y %m %l\n' | sort && find . -type f -print0 | sort -z | xargs -0r sha256sum); }
backups() { find "$home/.config" -maxdepth 1 -name 'fcitx5-setup-backup-*' 2>/dev/null; }
setting() { as_tester kreadconfig6 --file "$1" --group "$2" --key "$3"; }
section() { awk -v name="[$1]" '/^\[/ { inside = $0 == name; next } inside && NF && !/^#/' "$config/fcitx5/config" | xargs; }
im() { setting kwinrc Wayland InputMethod; }
is() { [[ $1 == "$2" ]] || problem "\"$1\" instead of \"$2\""; }
still() { # folder, its earlier state
    local now; now=$(state "$1")
    [[ $now == "$2" ]] || problem "changed in $1:"$'\n'"$(diff <(echo "$2") <(echo "$now") | head -n 8)"
}

# A session start of Debian with the real files of im-config, for the user of $home: prints the input method variables of the session and
# "fcitx5 -d" when im-config starts it. An X session starts under "set -e".
im_config_session() { # wayland or x11, desktop
    rm -f /tmp/im-config-starts
    as_tester "XDG_SESSION_TYPE=$1" "XDG_CURRENT_DESKTOP=${2:-KDE}" sh -e -c 'STARTUP=/bin/true
case $XDG_SESSION_TYPE in
    wayland) set +e; . /etc/profile.d/im-config_wayland.sh; STARTUP="env IM_CONFIG_CHECK_ENV=1 im-launch true" ;;
    *) . /etc/X11/Xsession.d/70im-config_launch ;;
esac
env | grep -E "^(XMODIFIERS|[A-Z]+_IM_MODULE)=." | sort || true
$STARTUP' 2>&1
    cat /tmp/im-config-starts 2>/dev/null || true
}

stub() { printf '#!/bin/sh\n%s\n' "$2" >"$1"; chmod 755 "$1"; } # file, commands

selected_after() { [[ $(im) == /usr/share/applications/org.fcitx.Fcitx5.desktop ]] || problem "after $1: \"$(im)\" is selected"; }

# A Plasma Wayland session made of stubs in /opt/session, with its state in /tmp/session:
#   log       the calls that matter, in their order
#   kwin      KWin runs; it starts Fcitx5 when an entry is selected and stops it when the entry is cleared
#   fcitx5    Fcitx5 runs; the content is its process number
#   addons    the answer of Fcitx5 about its addons; a new Fcitx5 knows Punto when it is installed
#   punto     the tray program runs
#   shortcuts how the shortcut service behaves: follows, silent (answers, but the file stays) or stubborn (every change of the file is lost)
#   interrupt the script gets a signal when it clears the entry
#   lost      the notifications of kwriteconfig6 get lost, as they sometimes do on a busy system: KWin hears only "busctl emit"
#   slow      so many questions about addons a new Fcitx5 leaves unanswered: its process is there before its D-Bus name
make_session_stubs() {
    mkdir -p /opt/session
    stub /opt/session/sudo 'exit 0'
    stub /opt/session/punto 'exit 0'
    stub /opt/session/ps 'case "$*" in *ppid=*) echo 1 ;; *) echo kwin_wayland ;; esac'
    stub /opt/session/pkill 'rm -f /tmp/session/fcitx5'
    stub /opt/session/systemctl 'exit 0'
    stub /opt/session/systemd-run 'echo "systemd-run $*" >>/tmp/session/log; touch /tmp/session/punto'
    stub /opt/session/pgrep 'for name; do :; done
case $name in kwin_wayland) name=kwin ;; esac
[ -e "/tmp/session/$name" ] && cat "/tmp/session/$name"'
    stub /opt/session/dbus-send 'flags=no; [ ! -s "$HOME/.local/share/icons/hicolor/scalable/apps/punto-flag-ru.svg" ] || flags=yes
echo "dbus-send $* flags:$flags" >>/tmp/session/log'
    stub /opt/session/busctl 'case "$*" in
    *GetAddonsV2*)
        [ -e /tmp/session/fcitx5 ] || exit 1
        slow=$(cat /tmp/session/slow 2>/dev/null || echo 0)
        if [ "$slow" -gt 0 ]; then echo $((slow - 1)) >/tmp/session/slow; exit 1; fi
        cat /tmp/session/addons ;;
    *"emit /kwinrc "*"1 Wayland 1 11 73 110 112 117 116 77 101 116 104 111 100") read_entry ;;
    *"emit /kxkbrc "*) echo "busctl $*" >>/tmp/session/log ;;
    *setForeignShortcutKeys*)
        echo "busctl $*" >>/tmp/session/log
        [ "$(cat /tmp/session/shortcuts)" = follows ] || exit 0
        while [ "$1" != setForeignShortcutKeys ]; do shift; done
        entry=$(kreadconfig6 --file kglobalshortcutsrc --group "$4" --key "$5" | sed -E "s/^([^\\,]|\\\\.)*/none/")
        /usr/bin/kwriteconfig6 --file kglobalshortcutsrc --group "$4" --key "$5" "$entry" ;;
    *) exit 1 ;;
esac'
    stub /opt/session/kwriteconfig6 'echo "kwriteconfig6 $*" >>/tmp/session/log
case "$*" in *kglobalshortcutsrc*) [ "$(cat /tmp/session/shortcuts)" != stubborn ] || exit 0 ;; esac
/usr/bin/kwriteconfig6 "$@"
case "$*" in *"--key InputMethod "*) ;; *) exit 0 ;; esac
[ -e /tmp/session/lost ] || read_entry
for value; do :; done
if [ -z "$value" ] && [ -e /tmp/session/interrupt ]; then rm /tmp/session/interrupt; kill -TERM $PPID; sleep 0.2; fi'
    stub /opt/session/read_entry '[ -e /tmp/session/kwin ] || exit 0
if [ -z "$(kreadconfig6 --file kwinrc --group Wayland --key InputMethod)" ]; then rm -f /tmp/session/fcitx5
elif [ ! -e /tmp/session/fcitx5 ]; then echo $$ >/tmp/session/fcitx5; echo 2 >/tmp/session/slow; addons true; fi'
    # $1: is Punto enabled? A comment with quotes and brackets must not disturb the reader.
    stub /opt/session/addons 'punto=; [ ! -e /usr/share/fcitx5/addon/punto.conf ] || punto=",[\"punto\",\"Punto\",\"Converts \\\"text\\\", [a]\",1,true,$1,false,[],[]]"
printf "%s\n" "{\"type\":\"a(sssibbbasas)\",\"data\":[[[\"clipboard\",\"Clipboard\",\"\",1,true,false,false,[\"punto\"],[]]$punto,[\"xcb\",\"XCB\",\"\",1,true,true,false,[],[]]]]}" >/tmp/session/addons'
}
new_session() { # stopped or running: Fcitx5 at the start
    rm -rf /tmp/session; mkdir /tmp/session
    touch /tmp/session/log /tmp/session/kwin; echo follows >/tmp/session/shortcuts
    [[ $1 == stopped ]] || { echo 4711 >/tmp/session/fcitx5; /opt/session/addons true; }
    chown -R tester /tmp/session
}
logged() { grep -nF -- "$1" /tmp/session/log | head -n 1 | cut -d: -f1; }   # the line of the first such call
before() { [[ -n $(logged "$1") && -n $(logged "$2") && $(logged "$1") -lt $(logged "$2") ]] || problem "not in this order: $1, $2"; }

# What the scenarios "is refused" have in common: nothing was installed or written.
nothing_done() {
    fails
    is "$(packages | sha256sum)" "$packages_before"
    still "$home" "$home_before"
}

os_release() { # sed commands: a changed copy of the original file
    rm -f /etc/os-release
    sed "$@" /root/os-release >/etc/os-release
}

inside() {
    distro=$1 script=fcitx5-setup-$1.sh failed=0
    local config std=/usr/share/applications/org.fcitx.Fcitx5.desktop list before first other release expected run_command change
    case $distro in
        ubuntu) list='fcitx5 fcitx5-frontend-qt6 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-config-qt im-config dbus-bin' expected='Ubuntu 26.04' ;;
        debian) list='fcitx5 fcitx5-frontend-qt6 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-config-qt im-config dbus-bin' expected='Debian 13' ;;
        fedora) list='fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool dbus-tools' expected='Fedora' ;;
        opensuse) list='fcitx5 fcitx5-qt6 fcitx5-gtk3 fcitx5-gtk4 fcitx5-configtool dbus-1-tools' expected='openSUSE Tumbleweed' ;;
        arch) list='fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool' expected='Arch Linux' ;;
        manjaro) list='fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool' expected='Manjaro' ;;
    esac
    cp -L /etc/os-release /root/os-release
    home=/home/tester
    packages_before=$(packages | sha256sum)
    home_before=$(state "$home")

    # --- nothing is installed yet
    other='s/^ID=.*/ID=linuxmint/; s/^VERSION_ID=.*/VERSION_ID="23"/'
    os_release "$other"; run; nothing_done; says "$expected"
    # A derivative names its parent in ID_LIKE.
    os_release "s/^ID=.*/ID=neon\nID_LIKE=\"$(. /root/os-release; echo "$ID")\"/"; run; nothing_done; says "$expected"
    if [[ $distro == ubuntu ]]; then
        os_release 's/^VERSION_ID=.*/VERSION_ID="24.04"/'; run; nothing_done; says "$expected"
    fi
    if [[ $distro == debian ]]; then
        # Debian testing has no VERSION_ID.
        for change in 's/^VERSION_ID=.*/VERSION_ID="12"/' 's/^VERSION_ID=.*/VERSION_ID="14"/' '/^VERSION_ID=/d'; do
            os_release "$change"; run; nothing_done; says "$expected"
        done
    fi
    if [[ $distro == opensuse ]]; then
        os_release 's/^ID=.*/ID="opensuse-leap"/'; run; nothing_done; says "$expected"
    fi
    os_release ''
    check "Another distribution is refused"

    code=0; HOME=$home bash "$home/$script" >/tmp/out 2>&1 || code=$?
    nothing_done; says "normal user"
    check "Root is refused"

    for tool in kwriteconfig6 kreadconfig6; do
        mv "/usr/bin/$tool" /root/; run; mv "/root/$tool" /usr/bin/
        nothing_done; says "KDE Plasma 6"
    done
    check "System without Plasma 6 is refused"

    if [[ $distro == debian ]]; then
        # The real sudo: it knows without a password that this user has no rights, then it wants a password where no terminal is, then it is missing.
        useradd -m visitor; home=/home/visitor
        cp "/home/tester/$script" "$home/"; home_before=$(state "$home")
        for change in 'no rights' 'no terminal' 'no sudo'; do
            rm -f /etc/sudoers.d/visitor
            case $change in
                'no rights') echo 'Defaults:visitor !authenticate' >/etc/sudoers.d/visitor ;;
                'no sudo') mv /usr/bin/sudo /root/ ;;
            esac
            code=0
            (cd / && timeout 30 runuser -u visitor -- env -i "HOME=$home" LANG=C.UTF-8 PATH=/usr/bin:/bin bash "$home/$script") >/tmp/out 2>&1 </dev/null || code=$?
            [[ $change != 'no sudo' ]] || mv /root/sudo /usr/bin/
            [[ $code -ne 124 ]] || problem "$change: the script waits for something"
            nothing_done; says "usermod -aG sudo visitor"; says "root password"; says "restart the computer"
        done
        userdel -r visitor 2>/dev/null; home=/home/tester home_before=$(state /home/tester)
        check "User without sudo rights is refused"
    fi

    # sudo that refuses every package command stands for a package manager that fails.
    mkdir -p /root/stub /opt/stub
    stub /opt/stub/sudo '[ "$*" = true ]'
    echo '[Wayland]
InputMethod=/usr/share/applications/other.desktop' | put_file "$home/.config/kwinrc"
    before=$(state "$home")
    run PATH=/opt/stub:/usr/bin:/bin
    fails; still "$home" "$before"
    case $distro in arch | manjaro) says "sudo pacman -Syu" ;; esac
    check "Failed installation changes no settings"
    rm -r "$home/.config" /opt/stub/sudo

    # --- the first run
    run; exits 0
    # The packages are there now: from here on most runs skip the package manager, which takes most of the time.
    mkdir -p /opt/quick; stub /opt/quick/sudo 'exit 0'
    local quick=PATH=/opt/quick:/usr/bin:/bin
    check "Script works as a single file"
    cp /tmp/out /tmp/first-run
    for package in $list; do want installed "$package"; done
    check "Packages are installed"
    says "log out"; says "https://github.com/pet-projects-devlab/punto/releases"
    want test -s "$home/.config/fcitx5/profile"
    want test -L "$home/.config/systemd/user/graphical-session.target.wants/fcitx5-layout-osd.service"
    check "No user session"

    config=$home/.config
    is "$(im)" "$std"
    is "$(setting kxkbrc Layout Use)" true; is "$(setting kxkbrc Layout LayoutList)" us
    is "$(setting kxkbrc Layout VariantList)" ''; is "$(setting kxkbrc Layout DisplayNames)" ''
    is "$(grep -E '^(Name|DefaultIM|Default Layout)=' "$config/fcitx5/profile" | xargs)" \
        "$(echo 'Name="Группа 1" Default Layout=us DefaultIM=keyboard-ru Name=keyboard-us Name=keyboard-ru' | xargs)"
    is "$(section Hotkey/TriggerKeys)" '0=Control+Shift_L 1=Shift+Control_L'
    is "$(section Hotkey/EnumerateForwardKeys)" '0=Super+space'
    for list in AltTriggerKeys EnumerateGroupForwardKeys EnumerateGroupBackwardKeys; do
        want grep -qxF "[Hotkey/$list]" "$config/fcitx5/config"
        is "$(section "Hotkey/$list")" ''
    done
    want grep -qx 'ModifierOnlyKeyTimeout=600' "$config/fcitx5/config"
    want_not grep -qi 'Control+space' "$config/fcitx5/config"
    want grep -qx 'ShareInputState=All' "$config/fcitx5/config"
    want grep -qx 'ShowInputMethodInformation=False' "$config/fcitx5/config"
    want grep -qx 'showInputMethodInformationWhenFocusIn=False' "$config/fcitx5/config"
    want_not ls -d "$config/environment.d" "$config/plasma-workspace/env"
    # A program starts Fcitx5 over D-Bus during the run, and Fcitx5 writes its old profile when it ends.
    new_home /home/tester/started
    mkdir -p /opt/started; cp /opt/quick/sudo /opt/started/
    stub /opt/started/dbus-send 'case "$*" in *reloadConfig*) touch /tmp/fcitx5-runs ;; esac'
    stub /opt/started/pgrep 'case "$*" in *fcitx5) test -e /tmp/fcitx5-runs ;; *) exit 1 ;; esac'
    stub /opt/started/pkill 'rm /tmp/fcitx5-runs; echo old >"$HOME/.config/fcitx5/profile"'
    run PATH=/opt/started:/usr/bin:/bin; exits 0
    want_not test -e /tmp/fcitx5-runs
    want cmp "$home/.config/fcitx5/profile" "$config/fcitx5/profile"
    home=/home/tester
    check "Settings files are written"

    local data=$home/.local/share
    for lang in us ru; do
        want grep -q '</svg>' "$data/icons/hicolor/scalable/apps/punto-flag-$lang.svg"
        want grep -qx "Icon=punto-flag-$lang" "$data/fcitx5/inputmethod/keyboard-$lang.conf"
    done
    want test -x "$home/.local/bin/fcitx5-layout-osd"
    want bash -n "$home/.local/bin/fcitx5-layout-osd"
    want grep -qx 'ExecStart=%h/.local/bin/fcitx5-layout-osd' "$config/systemd/user/fcitx5-layout-osd.service"
    check "Indicator files are written"

    if [[ $distro == ubuntu ]]; then
        is "$(grep -c '^run_im fcitx5$' "$home/.xinputrc")" 1
        # an earlier choice is backed up
        new_home /home/tester/other-im
        echo 'run_im ibus' | put_file "$home/.xinputrc"
        run; exits 0
        want grep -qx 'run_im fcitx5' "$home/.xinputrc"
        is "$(cat "$(backups)/.xinputrc")" 'run_im ibus'
        home=/home/tester
        check "Ubuntu selects Fcitx5 for X11"
    fi

    if [[ $distro == debian ]]; then
        local all_set='CLUTTER_IM_MODULE=xim GTK_IM_MODULE=fcitx QT_IM_MODULE=fcitx SDL_IM_MODULE=fcitx XMODIFIERS=@im=fcitx'
        mv /usr/bin/fcitx5 /root/fcitx5
        stub /usr/bin/fcitx5 'echo "fcitx5 $*" >>/tmp/im-config-starts'
        # Without a file im-config acts on Wayland too, so the next lines can see what the script changes.
        new_home /home/tester/no-choice
        is "$(im_config_session wayland | xargs)" "$all_set fcitx5 -d"
        home=/home/tester
        is "$(im_config_session wayland)" ''
        check "Debian sets no variables on Wayland"

        is "$(im_config_session x11 | xargs)" "$all_set fcitx5 -d"
        for change in 'by hand' generated link; do
            new_home /home/tester/other-im
            case $change in
                'by hand') echo 'run_im ibus' | put_file "$home/.xinputrc" ;;
                generated) as_tester im-config -n fcitx5 >/dev/null 2>&1 || true ;;
                link) echo 'run_im ibus' | put_file "$home/dotfiles/xinputrc"; as_tester ln -s dotfiles/xinputrc "$home/.xinputrc" ;;
            esac
            want grep -q '^run_im ' "$home/.xinputrc"
            cp -L "$home/.xinputrc" /tmp/changed
            run "$quick"; exits 0
            want cmp "$home/.xinputrc" /home/tester/.xinputrc
            want cmp /tmp/changed "$(backups)/.xinputrc"
            if [[ $change == link ]]; then want cmp /tmp/changed "$home/dotfiles/xinputrc"; want_not test -L "$home/.xinputrc"; fi
            rm -rf "$home"
        done
        # A file that cannot be saved stays, and the script stops before it changes anything.
        new_home /home/tester/other-im
        echo 'run_im ibus' >"$home/.xinputrc"; chmod 600 "$home/.xinputrc"
        first=$(state "$home"); run "$quick"; fails; says "$home/.xinputrc"; still "$home" "$first"
        home=/home/tester
        mv /root/fcitx5 /usr/bin/fcitx5
        check "Debian selects Fcitx5 for X11"
    fi

    # --- the second run, also after Fcitx5 rewrote its files with comments, defaults and other empty values
    first=$(state "$home")
    run; exits 0; says "already"
    still "$home" "$first"; is "$(backups)" ''
    sed -i 's/^Layout=$/# Layout=/' "$config/fcitx5/profile"
    sed -i 's/^EnumerateWithTriggerKeys=True$/# &/; s/^\[Behavior\]$/&\n# Active By Default\nActiveByDefault=False/
        /^\[Hotkey\/EnumerateGroup/d; /^\[Hotkey\/AltTriggerKeys/d; s/^\[Hotkey\]$/&\nAltTriggerKeys=\nEnumerateGroupForwardKeys=\nEnumerateGroupBackwardKeys=/' "$config/fcitx5/config"
    first=$(state "$home")
    run; exits 0
    still "$home" "$first"; is "$(backups)" ''
    check "Second run changes nothing"

    # --- a setting that was changed is found and put back, the old file is in the backup
    local file
    for change in 'fcitx5/config:s/Super+space/Alt+space/' 'fcitx5/config:s/^EnumerateGroupForwardKeys=$/[Hotkey\/EnumerateGroupForwardKeys]\n0=Super+space/' \
        'fcitx5/config:/^EnumerateGroupForwardKeys=$/d' 'fcitx5/config:s/ShareInputState=All/ShareInputState=No/' \
        'fcitx5/profile:s/keyboard-ru/keyboard-by/' 'fcitx5/profile:/Items\/1/,/Layout/d' 'kxkbrc:s/^LayoutList=us/LayoutList=us,ru/' \
        'kwinrc:s/^InputMethod=.*/InputMethod=/' 'systemd/user/fcitx5-layout-osd.service:s/always/no/'; do
        ready_home change
        file=$home/.config/${change%%:*}
        sed -i "${change#*:}" "$file"; cp -a "$file" /tmp/changed
        run "$quick"; exits 0
        want cmp /tmp/changed "$(backups)/.config/${change%%:*}"
        run "$quick"; exits 0; says "already"
        [[ $(backups | wc -l) -eq 1 ]] || problem "$change: $(backups | wc -l) backup folders"
        rm -rf "$home"
    done

    # --- a home folder with a space, and with files of the user
    new_home "/home/tester/my home"
    config=$home/.config
    printf '[Compositing]\nEnabled=true\n\n[Wayland]\nInputMethod=/usr/share/applications/plasma-keyboard.desktop\n' | put_file "$config/kwinrc"
    printf '[Layout]\nLayoutList=us,ru\nVariantList=,phonetic\nOptions=grp:alt_shift_toggle\n' | put_file "$config/kxkbrc"
    printf '[Groups/0]\nName=Default\n' | put_file "$config/fcitx5/profile"
    printf '[Hotkey/TriggerKeys]\n0=Zenkaku_Hankaku\n' | put_file "$config/fcitx5/config"
    cp -a "$home" /tmp/before
    run; exits 0
    other=$(backups)
    [[ $other =~ /fcitx5-setup-backup-[0-9]{8}-[0-9]{6}$ ]] || problem "backup folder: $other"
    for file in kwinrc kxkbrc fcitx5/profile fcitx5/config; do want cmp "/tmp/before/.config/$file" "$other/.config/$file"; done
    says "$other"
    is "$(im)" "$std"; is "$(setting kxkbrc Layout LayoutList)" us; is "$(setting kxkbrc Layout VariantList)" ''
    # settings the script does not own stay
    is "$(setting kwinrc Compositing Enabled)" true; is "$(setting kxkbrc Layout Options)" ''
    first=$(state "$home"); run; exits 0; still "$home" "$first"

    # Configuration and data folders outside the home folder: their backup is inside the backup folder too.
    new_home /home/tester/xdg
    install -d -o tester /srv/conf /srv/data
    echo old | put_file /srv/conf/fcitx5/profile; echo old | put_file /srv/data/fcitx5/inputmethod/keyboard-us.conf
    run XDG_CONFIG_HOME=/srv/conf XDG_DATA_HOME=/srv/data; exits 0
    [[ $(find "$(backups)" -type f -name profile -exec cat {} +) == old ]] || problem "no backup of the outer profile"
    [[ $(find "$(backups)" -type f -name keyboard-us.conf -exec cat {} +) == old ]] || problem "no backup of the outer data file"
    want grep -q 'keyboard-ru' /srv/conf/fcitx5/profile
    want_not test -e "$home/.config/fcitx5"
    check "Changed files are backed up"

    # --- the layout switching of KDE; most cases in a session made of stubs
    make_session_stubs
    local session=PATH=/opt/session:/usr/bin:/bin options kept shortcuts next='Switch to Next Keyboard Layout' russian='Switch keyboard layout to Русская'
    while IFS='|' read -r options kept; do
        new_home /home/tester/options
        printf '[Layout]\nLayoutList=us,ru\nOptions=%s\nResetOldOptions=true\n' "$options" | put_file "$home/.config/kxkbrc"
        cp "$home/.config/kxkbrc" /tmp/changed
        new_session stopped
        run "$session"; exits 0
        is "$(setting kxkbrc Layout Options)" "$kept"; is "$(setting kxkbrc Layout ResetOldOptions)" true
        for list in ${options//,/ }; do case $list in grp:*) says "$list" ;; *) says_not "$list" ;; esac; done
        want cmp /tmp/changed "$(backups)/.config/kxkbrc"
        want grep -q -- '--notify --file kxkbrc .*LayoutList us$' /tmp/session/log
        want grep -q 'reloadConfig' /tmp/session/log
        first=$(state "$home"); run "$quick"; exits 0; says already; says_not Removed; still "$home" "$first"
        rm -rf "$home"
    done <<'EOF'
compose:ralt,grp:ctrl_shift_toggle,caps:escape,grp:alt_shift_toggle|compose:ralt,caps:escape
grp:lctrl_lshift_toggle|
compose:ralt, grp:win_space_toggle , grp_led:scroll|compose:ralt,grp_led:scroll
EOF
    check "KDE layout options are removed"

    for shortcuts in follows silent stubborn "no session"; do
        new_home /home/tester/shortcuts
        put_file "$home/.config/kglobalshortcutsrc" <<'EOF'
[KDE Keyboard Layout Switcher]
Switch keyboard layout to Русская=Ctrl+\\,,none,Switch keyboard layout to Русская
Switch to Last-Used Keyboard Layout=Meta+Alt+L,Meta+Alt+L,Switch to Last-Used Keyboard Layout
Switch to Next Keyboard Layout=Ctrl+Shift+\tMeta+Space\tCtrl++,Meta+Alt+K,Switch to Next Keyboard Layout
_k_friendly_name=Keyboard Layout Switcher

[kwin]
Overview=Meta+Shift+W,Meta+W,Toggle Overview
EOF
        cp "$home/.config/kglobalshortcutsrc" /tmp/changed
        new_session stopped; echo "$shortcuts" >/tmp/session/shortcuts
        if [[ $shortcuts == "no session" ]]; then run "$quick"; else run "$session"; fi
        exits 0
        want cmp /tmp/changed "$(backups)/.config/kglobalshortcutsrc"
        want grep -qx 'Overview=Meta+Shift+W,Meta+W,Toggle Overview' "$home/.config/kglobalshortcutsrc"
        want grep -q '^Switch to Last-Used Keyboard Layout=Meta+Alt+L,Meta+Alt+L,' "$home/.config/kglobalshortcutsrc"
        if [[ $shortcuts == stubborn ]]; then
            says "Warning: the KDE shortcut \"$next\""; says_not "Removed the"
        else
            for list in "$next" "$russian"; do
                [[ $(setting kglobalshortcutsrc 'KDE Keyboard Layout Switcher' "$list") == none,* ]] || problem "$shortcuts: $list is not none"
            done
            says "Removed the KDE shortcut \"$next\": Ctrl+Shift, Meta+Space, Ctrl++"
            says "Removed the KDE shortcut \"$russian\": Ctrl+,"
            first=$(state "$home"); run "$quick"; exits 0; says already; says_not Removed; still "$home" "$first"
        fi
        case $shortcuts in
            follows)
                before setForeignShortcutKeys 'LayoutList us'
                want_not grep -q 'kwriteconfig6.*kglobalshortcutsrc' /tmp/session/log
                ;;
            silent | "no session") want grep -q "^$next=none,Meta+Alt+K,$next\$" "$home/.config/kglobalshortcutsrc" ;;
        esac
        rm -rf "$home"
    done
    check "KDE layout shortcuts are cleared"

    new_home /home/tester/keyboard
    printf '[Layout]\nModel=pc104\nOptions=compose:ralt, caps:escape\nSwitchMode=Window\n' | put_file "$home/.config/kxkbrc"
    printf '[Keyboard]\nNumLock=0\nRepeatDelay=300\n' | put_file "$home/.config/kcminputrc"
    printf '[KDE Keyboard Layout Switcher]\n%s=Meta+Alt+K,Meta+Alt+K,%s\nother=none,none,\n_k_friendly_name=x,y,z\n\n[kwin]\nOverview=Ctrl+F1,Meta+W,\n' "$next" "$next" |
        put_file "$home/.config/kglobalshortcutsrc"
    cp -a "$home/.config" /tmp/keyboard
    new_session stopped
    run "$session"; exits 0; says_not Removed
    want cmp /tmp/keyboard/kcminputrc "$home/.config/kcminputrc"
    want cmp /tmp/keyboard/kglobalshortcutsrc "$home/.config/kglobalshortcutsrc"
    is "$(setting kxkbrc Layout Model)" pc104; is "$(setting kxkbrc Layout SwitchMode)" Window
    is "$(setting kxkbrc Layout Options)" 'compose:ralt, caps:escape'
    check "Other KDE keyboard settings stay"

    # --- the end of a run in a session
    new_home /home/tester/session
    new_session running
    run "$session" XDG_SESSION_TYPE=wayland; exits 0
    says "Fcitx5 is running"; says "Left Ctrl+Shift"; says "Super+Space"; says_not "log in again"
    says "run this script again, or log out and log in"
    before 'iconChanged int32:0 flags:yes' "--key InputMethod $std"
    want test -e /tmp/session/fcitx5
    # The notifications of kwriteconfig6 are lost.
    new_home /home/tester/lost
    printf '[Layout]\nLayoutList=us,ru\n' | put_file "$home/.config/kxkbrc"
    new_session running; touch /tmp/session/lost
    run "$session"; exits 0; says "Fcitx5 is running"; says_not "log in again"
    want_not grep -qx 4711 /tmp/session/fcitx5
    want grep -q "emit /kxkbrc .* 1 Layout 1 10 76 97 121 111 117 116 76 105 115 116$" /tmp/session/log      # LayoutList in bytes
    check "No login is asked for when Fcitx5 runs"

    # --- Punto is installed
    local addon=/usr/share/fcitx5/addon/punto.conf enabled
    for enabled in true false; do
        ready_home known
        touch "$addon"; new_session running; /opt/session/addons "$enabled"
        first=$(state "$home")
        run "$session"; exits 0; says already
        is "$(cat /tmp/session/fcitx5)" 4711; is "$(cat /tmp/session/log)" ''; want_not test -e /tmp/session/punto
        still "$home" "$first"; is "$(backups)" ''
        rm -rf "$home"
    done
    # A full run starts Fcitx5 again, but not the tray program that the user ended.
    new_home /home/tester/known; new_session running
    run "$session"; exits 0; want_not test -e /tmp/session/punto; says "Fcitx5 is running"; says_not "log in again"
    rm -rf "$home"
    check "Known Punto is left alone"

    for enabled in running stopped; do
        ready_home load
        rm "$addon"; new_session "$enabled"; touch "$addon"
        run "$session"; exits 0; says_not "log in again"
        want test -e /tmp/session/fcitx5; want_not grep -qx 4711 /tmp/session/fcitx5
        is "$(grep -c '^systemd-run .* punto$' /tmp/session/log)" 1
        selected_after "the reload"; is "$(backups)" ''
        first=$(cat /tmp/session/fcitx5 2>/dev/null || true); run "$session"; exits 0; is "$(cat /tmp/session/fcitx5)" "$first"
        rm -rf "$home"
    done
    # Without KWin of a Wayland session nothing is started again.
    ready_home load; rm "$addon"; new_session running; touch "$addon"; rm /tmp/session/kwin
    run "$session"; exits 0; says "log out and log in again"; is "$(cat /tmp/session/fcitx5)" 4711; is "$(cat /tmp/session/log)" ''
    rm -rf "$home"
    check "Punto works after another run - in a session of stubs"

    new_home /home/tester/first; new_session stopped
    run "$session"; exits 0; want test -e /tmp/session/punto; says_not "log in again"
    check "Punto installed before the script works at once - in a session of stubs"

    ready_home cut; rm "$addon"; new_session running; touch "$addon" /tmp/session/interrupt
    run "$session"; fails; want_not test -e /tmp/session/interrupt; selected_after "a signal"; is "$(backups)" ''; want_not test -e /tmp/session/punto
    check "Interrupted reload leaves Fcitx5 selected"
    rm "$addon"

    # --- kwinrc without the group, and an entry the user chose
    new_home /home/tester/nogroup
    printf '[Compositing]\nEnabled=true\n' | put_file "$home/.config/kwinrc"
    run; exits 0; is "$(im)" "$std"
    new_home /home/tester/entry
    printf '[Wayland]\nInputMethod=/home/tester/My-FCITX5-wrapper.desktop\n' | put_file "$home/.config/kwinrc"
    run; exits 0; is "$(im)" /home/tester/My-FCITX5-wrapper.desktop
    check "Selected Fcitx5 entry is kept"

    # --- warnings
    home=/home/tester
    run XDG_SESSION_TYPE=wayland GTK_IM_MODULE=fcitx; exits 0; says GTK_IM_MODULE; says_not QT_IM_MODULE
    run XDG_SESSION_TYPE=wayland QT_IM_MODULE=ibus; exits 0; says QT_IM_MODULE; says_not GTK_IM_MODULE
    run XDG_SESSION_TYPE=wayland; exits 0; says_not IM_MODULE
    check "Input method variables are reported"

    if [[ $distro == debian ]]; then
        new_home /home/tester/variables; new_session stopped
        run "$session" XDG_SESSION_TYPE=wayland QT_IM_MODULE=fcitx; exits 0
        says "im-config sets"; says "Fcitx5 is running"
        [[ $(sed -n '/Fcitx5 is running/,$p' /tmp/out) == *"log in again"* ]] || problem "the closing message asks for no new login"
        first=$(state "$home")
        run "$session" XDG_SESSION_TYPE=wayland QT_IM_MODULE=fcitx; exits 0
        says already; says "im-config sets"; says "log in again"; still "$home" "$first"
        # On X11 im-config is right to set them.
        rm -f "$home/.xinputrc"
        run "$session" XDG_SESSION_TYPE=x11 QT_IM_MODULE=fcitx; exits 0; says_not "im-config sets"; says_not "log in again"
        home=/home/tester
        check "Variables of im-config are explained"
    fi

    if [[ $distro == fedora ]]; then
        run; says_not "tested on"
        os_release 's/^VERSION_ID=.*/VERSION_ID=44/'
        run; exits 0; says "tested on Fedora 45"
        os_release ''
        check "Another Fedora release gets a warning"
        want_not installed fcitx5-autostart; run; says_not "fcitx5-autostart"
        dnf install -y fcitx5-autostart >/dev/null 2>&1
        run; exits 0; says "sudo dnf remove fcitx5-autostart"
        check "Fedora autostart package is reported"
    fi

    # --- interrupted: a folder that cannot be created, and a signal while the files are written
    new_home /home/tester/broken
    printf '[Wayland]\nInputMethod=/usr/share/applications/org.fcitx.Fcitx5.desktop\n' | put_file "$home/.config/kwinrc"
    as_tester touch "$home/.local"
    run; fails; selected_after "an error"
    new_home /home/tester/broken2
    printf '[Wayland]\nInputMethod=/usr/share/applications/plasma-keyboard.desktop\n' | put_file "$home/.config/kwinrc"
    as_tester touch "$home/.local"
    run; fails; selected_after "an error, another method selected"
    new_home /home/tester/broken3
    stub /opt/stub/dbus-send 'kill -TERM $PPID; sleep 0.2'
    run PATH=/opt/stub:/opt/quick:/usr/bin:/bin; fails; selected_after "a signal"
    # A second signal while Fcitx5 is being selected: it reaches the script and the running command.
    new_home /home/tester/broken4
    stub /opt/stub/dbus-send 'kill -INT $PPID
(sleep 0.5; pkill -TERM -P $PPID kwriteconfig6; kill -TERM $PPID) >/dev/null 2>&1 &'
    stub /opt/stub/kwriteconfig6 'sleep 1; exec /usr/bin/kwriteconfig6 "$@"'
    run PATH=/opt/stub:/opt/quick:/usr/bin:/bin; fails; selected_after "a second signal"
    rm /opt/stub/dbus-send /opt/stub/kwriteconfig6
    # The reader of the output ends, for example a pager.
    new_home /home/tester/broken5
    printf '[Wayland]\nInputMethod=%s\n' "$std" | put_file "$home/.config/kwinrc"
    run_command=(env -i "HOME=$home" "$quick" LANG=C.UTF-8 bash "/home/tester/$script")
    (cd / && sudo -u tester "${run_command[@]}" 2>/dev/null </dev/null | sed '/Stopping Fcitx5/q' >/tmp/out) || true
    selected_after "a closed output"
    check "Interrupted run leaves Fcitx5 selected"

    exit "$failed"
}

# --------------------------------------------------------------------------------------------------------------------------

[[ $# -ge 1 ]] || usage
case $1 in
    --inside)
        [[ $2 != *-hyprland ]] || . /root/hyprland.sh
        inside "${@:2}"
        ;;
    all)
        logs=$here/../build/setup-tests
        mkdir -p "$logs"
        export PUNTO_TEST_CPUS=$((cpus > ${#DISTROS[@]} ? cpus / ${#DISTROS[@]} : 1))
        for distro in "${DISTROS[@]}"; do
            while [[ $(jobs -rp | wc -l) -ge $((cpus / PUNTO_TEST_CPUS)) ]]; do sleep 1; done
            bash "$here/test.sh" "$distro" >"$logs/$distro.log" 2>&1 &
            pids[$!]=$distro
        done
        status=0
        for pid in "${!pids[@]}"; do
            code=0; wait "$pid" || code=$?
            [[ $code -eq 0 ]] || status=1
            log=$logs/${pids[$pid]}.log
            echo "${pids[$pid]}: exit $code, $(grep -c '^PASS' "$log" || true) PASS, $(grep -c '^FAIL' "$log" || true) FAIL ($log)"
            grep '^FAIL' "$log" || true
        done
        exit "$status"
        ;;
    *) [[ " ${DISTROS[*]} " == *" $1 "* ]] || usage; test_distro "$@" ;;
esac
