#!/bin/bash
# Live stand for the Punto Fcitx5 addon.
#
# Runs in a Linux shell without a desktop (WSL): Xvfb, the real fcitx5 binary with the real keyboard,
# xim, dbus and dbusfrontend addons and the built libpunto.so, and a real client application. Keys are
# typed with xdotool; the client runs `stty raw -echo; cat > <file>`, so the file holds the bytes the
# application produced, in order (`^?` per BackSpace). Packages missing on the host are fetched with
# `apt-get download` into $PUNTO_LIVE_DIR (default ~/punto-live); nothing is installed system-wide.
#
# Usage:
#   tools/live/live.sh setup                      fetch and unpack fcitx5, xterm and the Qt/GTK frontends
#   tools/live/live.sh run <xterm|konsole> [punto|nopunto] [build-dir]
# Needs on the host: Xvfb, xdotool, dbus-launch, apt-get, Fcitx5 5.1.7 libraries; konsole for `konsole`.
set -u
LIVE=${PUNTO_LIVE_DIR:-$HOME/punto-live}
ROOT=$LIVE/root
LIB=$ROOT/usr/lib/x86_64-linux-gnu

setup() {
    mkdir -p "$LIVE/debs" "$ROOT"
    cd "$LIVE/debs" || exit 1
    apt-get download fcitx5 xterm fcitx5-frontend-qt5 fcitx5-frontend-gtk3 libfcitx5-qt1 libfcitx5gclient2
    for deb in *.deb; do dpkg -x "$deb" "$ROOT"; done
    echo "unpacked into $ROOT"
}

run() {
    local app=$1 mode=${2:-punto}
    local build=${3:-$(cd "$(dirname "$0")/../.." && pwd)/build}
    local home=$LIVE/home out=/tmp/punto-live-$app
    rm -rf "$home"; mkdir -p "$home/config/fcitx5" "$home/data/fcitx5/addon" "$home/run"
    chmod 700 "$home/run"
    cp "$build/fcitx5/punto.conf" "$home/data/fcitx5/addon/"
    cat > "$home/config/fcitx5/profile" <<'PROFILE'
[Groups/0]
Name=Default
Default Layout=us
DefaultIM=keyboard-ru

[Groups/0/Items/0]
Name=keyboard-us
Layout=

[Groups/0/Items/1]
Name=keyboard-ru
Layout=

[GroupOrder]
0=Default
PROFILE
    export XDG_CONFIG_HOME=$home/config XDG_DATA_HOME=$home/data XDG_RUNTIME_DIR=$home/run
    export FCITX_ADDON_DIRS=$build/fcitx5:$LIB/fcitx5:/usr/lib/x86_64-linux-gnu/fcitx5
    export LD_LIBRARY_PATH=$LIB LANG=C.UTF-8 LC_ALL=C.UTF-8 DISPLAY=:77 XMODIFIERS=@im=fcitx
    rm -f "$out"

    pkill -f "Xvfb :77" 2>/dev/null; sleep 0.3
    Xvfb :77 -screen 0 1024x768x24 >"$home/xvfb.log" 2>&1 &
    local xvfb=$!
    sleep 1.5
    eval "$(dbus-launch --sh-syntax)"
    local disabled="classicui,notificationitem,kimpanel,wayland,waylandim,ibusfrontend,fcitx4frontend"
    disabled="$disabled,clipboard,emoji,quickphrase,unicode,spell,notifications,imselector,virtualkeyboard"
    [ "$mode" = nopunto ] && disabled="$disabled,punto"
    "$ROOT/usr/bin/fcitx5" --disable="$disabled" >"$home/fcitx5.log" 2>&1 &
    local fcitx=$!
    sleep 2.5

    local client
    case $app in
        xterm) "$ROOT/usr/bin/xterm" -u8 -e sh -c "stty raw -echo; cat > $out" >"$home/app.log" 2>&1 & client=$! ;;
        konsole) QT_IM_MODULE=fcitx QT_PLUGIN_PATH=$LIB/qt5/plugins:/usr/lib/x86_64-linux-gnu/qt5/plugins \
                     konsole --nofork -e sh -c "stty raw -echo; cat > $out" >"$home/app.log" 2>&1 & client=$! ;;
        *) echo "unknown app: $app" >&2; return 2 ;;
    esac
    sleep 4
    local win
    win=$(xdotool search --pid "$client" 2>/dev/null | tail -1)
    [ -z "$win" ] && win=$(xdotool search --onlyvisible --name . 2>/dev/null | tail -1)
    xdotool windowfocus --sync "$win" 2>/dev/null; sleep 0.5

    im() { "$ROOT/usr/bin/fcitx5-remote" -n 2>/dev/null; }
    k() { xdotool key --delay 80 "$@"; sleep 0.4; }
    echo "start: $(im)"
    k g h b d t n; k Pause; echo "1 ghbdtn+Pause: $(im)"; k Return
    k Pause; echo "2 empty line+Pause: $(im)"
    k g h b d t n; k Pause; k Pause; echo "3 ghbdtn+Pause+Pause: $(im)"; k Return
    k g h b d t n space; k Pause; echo "4 'ghbdtn '+Pause: $(im)"; k Return
    sleep 0.5
    echo "--- bytes (cat -A, one line per Return) ---"
    sed 's/\r/\n/g' "$out" 2>/dev/null | cat -A || echo "(no output)"
    kill "$client" "$fcitx" "$xvfb" "$DBUS_SESSION_BUS_PID" 2>/dev/null
}

case ${1:-} in
    setup) setup ;;
    run) shift; run "$@" ;;
    *) sed -n '2,15p' "$0"; exit 2 ;;
esac
