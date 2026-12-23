#!/bin/bash
# Live checks of the IBus engine and the Shell extension in a GNOME session on another machine, normally a VM: the checks type into the
# focused window there and restart its session.
#
# PUNTO_GNOME_SSH is the command that reaches the machine, e.g. "ssh user@vm". Needed there: sudo without
# password, automatic login, python3-evdev, xterm and wl-clipboard for one part, and a user that may write to /dev/uinput; for `install` also
# cmake, ninja, g++ and libibus-1.0-dev, for `tests` also catch2, ibus, gjs and dbus-daemon.
#
# Usage, from the checkout root:
#   tools/live/gnome.sh install           build HEAD there, install it to /usr, set both sources, restart the session,
#                                         enable the extension
#   tools/live/gnome.sh tests             build HEAD there with its tests and run those of ibus/ and gnome/, which need no session:
#                                         the IBus and gjs there are other versions than those of the build machine
#   tools/live/gnome.sh package FILE.deb  install or update the package punto-gnome as a user does it, with punto-gnome-setup only
#                                         on the first install (so start again from a clean machine when that one failed),
#                                         restart the session, check the extension and the versions
#   tools/live/gnome.sh remove            undo the setup, remove the package, restart the session, check both layouts
#   tools/live/gnome.sh check [part...]   run checks (default: all); the parts are listed in gnome-check.py
#   tools/live/gnome.sh bare              a session with the extension, but without the engine and its settings
#   tools/live/gnome.sh sessions [count]  restart the session `count` times (5), convert the first word after each start and undo it
set -euo pipefail

read -ra remote <<<"${PUNTO_GNOME_SSH:?the ssh command that reaches the GNOME machine}"
on_vm() { "${remote[@]}" "$@"; }

# Commands started over ssh do not have the environment of the graphical session.
in_session='export XDG_RUNTIME_DIR=/run/user/$(id -u); export DBUS_SESSION_BUS_ADDRESS=unix:path=$XDG_RUNTIME_DIR/bus
while read -r line; do case $line in WAYLAND_DISPLAY=*|DISPLAY=*|XAUTHORITY=*|XDG_*=*|*_IM_MODULE=*|XMODIFIERS=*)
export "$line";; esac; done < <(systemctl --user show-environment)'

wait_for_session() {
    on_vm 'for _ in $(seq 60); do
    pgrep -x -u "$(id -u)" gnome-shell >/dev/null && pgrep -x -u "$(id -u)" ibus-daemon >/dev/null && sleep 5 && exit 0
    sleep 0.5
done
exit 1'
}

# A plain restart of GDM can end at the login screen: the new session comes before the old one is gone. A reboot, which
# empties /tmp, is the last resort.
restart_session() {
    on_vm 'sudo systemctl stop gdm
for _ in $(seq 60); do
    pgrep -x -u "$(id -u)" "gnome-shell|ibus-daemon" >/dev/null || break
    sleep 0.5
done
sudo systemctl start gdm'
    wait_for_session && return
    echo "NOTE  no session after the start of GDM, the machine is rebooted" >&2
    local boot now
    boot=$(on_vm 'cat /proc/sys/kernel/random/boot_id')
    on_vm 'sudo systemctl reboot' || true
    for _ in $(seq 60); do
        sleep 3
        now=$(on_vm 'cat /proc/sys/kernel/random/boot_id' 2>/dev/null) || continue
        [ "$now" = "$boot" ] || break
    done
    wait_for_session || { echo "the session did not start" >&2; exit 1; }
}

send_head() {
    # Without the line ending conversion of a checkout on Windows.
    git -c core.autocrlf=false archive HEAD | on_vm "rm -rf ~/$1 && mkdir ~/$1 && tar -x -C ~/$1"
}

run_checks() {
    on_vm 'cat >/tmp/gnome-check.py' <"$(dirname "$0")/gnome-check.py"
    on_vm "$in_session
python3 /tmp/gnome-check.py $*"
}

case ${1:-} in
    install)
        send_head punto-src
        on_vm 'set -e
cd ~/punto-src
cmake -S . -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr -DPUNTO_IBUS=ON -DPUNTO_GNOME=ON -DPUNTO_FCITX5=OFF -DBUILD_TESTING=OFF >/dev/null
cmake --build build >build.log || { cat build.log >&2; exit 1; }
sudo cmake --install build
sudo glib-compile-schemas /usr/share/glib-2.0/schemas'
        on_vm "$in_session
gsettings set org.gnome.desktop.input-sources sources \"[('ibus', 'punto-us'), ('ibus', 'punto-ru')]\""
        restart_session
        on_vm "$in_session
gnome-extensions enable punto@devlab.by; sleep 2
gnome-extensions info punto@devlab.by | tee /dev/stderr | grep -q 'State: ACTIVE'"
        ;;
    tests)
        send_head punto-tests
        on_vm 'set -e
cd ~/punto-tests
cmake -S . -B build -G Ninja -DPUNTO_IBUS=ON -DPUNTO_GNOME=ON -DPUNTO_FCITX5=OFF >/dev/null
cmake --build build >build.log || { cat build.log >&2; exit 1; }
result=0
for part in ibus gnome; do
    ctest --test-dir build/$part --output-on-failure || result=1
done
exit $result'
        ;;
    package)
        # Not "a package was removed", which dpkg-query can still know. An answer in words, so that a failed ssh is an error.
        first_install=$(on_vm 'dpkg-query -W -f="\${Status}" punto-gnome 2>/dev/null | grep -q "install ok installed" \
&& echo no || echo yes')
        on_vm 'cat >/var/tmp/punto-gnome.deb' <"${2:?the package file}"
        on_vm 'sudo apt-get install -y /var/tmp/punto-gnome.deb'
        if [ "$first_install" = yes ]; then
            on_vm "$in_session
punto-gnome-setup"
        fi
        restart_session
        on_vm "$in_session"'
version=$(dpkg-deb -f /var/tmp/punto-gnome.deb Version)
info=$(gnome-extensions info punto@devlab.by)
printf "%s\n" "$info" "package: $(dpkg-query -W -f="\${Version}" punto-gnome), file: $version"
gsettings get org.gnome.desktop.input-sources sources
[ "$(dpkg-query -W -f="\${Version}" punto-gnome)" = "$version" ] || { echo "the package has another version" >&2; exit 1; }
printf "%s\n" "$info" | grep -q "State: ACTIVE" || { echo "the extension is not active" >&2; exit 1; }
printf "%s\n" "$info" | grep -q "Version: ${version%-*}\$" || { echo "the extension has another version" >&2; exit 1; }'
        ;;
    remove)
        on_vm "$in_session
punto-gnome-setup --undo"
        on_vm 'sudo apt-get remove -y punto-gnome'
        restart_session
        "$0" check plain
        ;;
    check)
        shift
        run_checks "$@"
        ;;
    sessions)
        for _ in $(seq "${2:-5}"); do
            restart_session
            run_checks first
        done
        ;;
    bare)
        put_back() {
            on_vm 'cd ~/punto-away || exit 0
[ ! -e org.punto.ibus.gschema.xml ] || sudo mv org.punto.ibus.gschema.xml /usr/share/glib-2.0/schemas/
[ ! -e punto.xml ] || sudo mv punto.xml /usr/share/ibus/component/
[ ! -e ibus-engine-punto ] || sudo mv ibus-engine-punto /usr/libexec/
sudo glib-compile-schemas /usr/share/glib-2.0/schemas'
            restart_session
        }
        trap put_back EXIT
        on_vm 'mkdir -p ~/punto-away && sudo mv /usr/share/glib-2.0/schemas/org.punto.ibus.gschema.xml \
/usr/share/ibus/component/punto.xml /usr/libexec/ibus-engine-punto ~/punto-away/
sudo glib-compile-schemas /usr/share/glib-2.0/schemas'
        restart_session
        run_checks bare
        ;;
    *)
        sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0" >&2
        exit 2
        ;;
esac
