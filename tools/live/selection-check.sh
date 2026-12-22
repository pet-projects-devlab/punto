#!/usr/bin/env bash
# Live check of the Punto selection hotkeys in a KDE Plasma Wayland session (scenarios of the requirement
# "Selection works in KDE applications").
#
# Usage: tools/live/selection-check.sh <kate|firefox|writer|konsole>
#
# Types into a new window of the application with ydotool and reads the result back: Kate and Writer from the
# saved document, Firefox from the window title, Konsole from the output of `cat`. Prints PASS or FAIL per
# scenario and leaves a screenshot in $WORK. Exit code 0 when everything passed.
# Needs: Fcitx5 with `keyboard-us` and `keyboard-ru` in one group, ydotool, spectacle and the session helpers
# drive.sh (activate, guard, key, kwin_js, im, set_im) in $PUNTO_DRIVE. The application must not be running yet.
# Do not touch the keyboard or the mouse meanwhile.
set -u
# shellcheck disable=SC1090
source "${PUNTO_DRIVE:-$HOME/punto-test/drive.sh}"
APP=${1:-}
WORK=$(mktemp -d "/tmp/punto-selection-$APP.XXXX")
SHIFT=42 CTRL=29 ALT=56
PID="" FAILED=0

# Line pairs: the action once, then the action and its undo. The last two pairs are selected as two lines.
TEXT=$'aa ghbdtn zz\naa ghbdtn zz\naa ghbdtn zz\naa ghbdtn zz\naa ghbdtn zz\naa ghbdtn zz\nghbdtn\nvbh\nghbdtn\nvbh\nend'

die() { echo "ABORT: $*" >&2; exit 2; }
cleanup() { [ -n "$PID" ] && kill -9 "$PID" 2>/dev/null; }
trap cleanup EXIT
check() { # <scenario> <expected> <got>
    if [ "$2" = "$3" ]; then echo "PASS $1"; else echo "FAIL $1: expected '$2', got '$3'"; FAILED=1; fi
}
keys() { local k; for k in "$@"; do ydotool key "$k:1" "$k:0"; done; sleep 0.15; }
with() { local m=$1 k args=(); shift; for k in "$@"; do args+=("$k:1" "$k:0"); done; ydotool key "$m:1" "${args[@]}" "$m:0"; sleep 0.25; }
repeat() { local i; for ((i = 0; i < $2; i++)); do echo "$1"; done; }
hotkey() { with "$1" "$KEY_PAUSE"; sleep 0.35; }
shot() { spectacle -b -n -a -o "$WORK/$1.png" >/dev/null 2>&1; echo "screenshot $WORK/$1.png"; }
caption() {
    local since; since=$(date '+%Y-%m-%d %H:%M:%S')
    kwin_js "print('PUNTO_CAPTION ' + workspace.activeWindow.caption);"
    journalctl --user --since "$since" --no-pager -o cat | grep -o 'PUNTO_CAPTION.*' | tail -1
}

HOME_KEY=102 END=107 UP=103 DOWN=108 RIGHT=106
# Escape first: the completion popup of Kate takes the arrow keys.
to_line() { keys 1; with $CTRL $HOME_KEY; [ "$1" -gt 1 ] && keys $(repeat $DOWN $(($1 - 1))); }
select_word() { to_line "$1"; keys $RIGHT $RIGHT $RIGHT; with $SHIFT $(repeat $RIGHT 6); }
select_two_lines() { to_line "$1"; with $SHIFT $DOWN $END; }
focused() { guard "$PID" || die "the window lost the focus"; }

# Waits for the process that `pgrep <arguments>` finds and stores its id in PID.
wait_pid() {
    local i
    for ((i = 0; i < 40; i++)); do PID=$(pgrep "$@") && return; sleep 0.25; done
}

start_app() {
    case $APP in
        kate)
            pgrep -x kate >/dev/null && die "Kate is already running"
            printf '%s\n' "$TEXT" > "$WORK/text.txt"
            setsid kate -n "$WORK/text.txt" >/dev/null 2>&1 </dev/null &
            wait_pid -n -x kate ;;
        firefox)
            pgrep -x firefox >/dev/null && die "Firefox is already running"
            mkdir "$WORK/profile"
            { echo '<!doctype html><meta charset=utf-8><title>-</title><textarea id=t autofocus cols=60 rows=20>'
              echo -n "$TEXT"; echo '</textarea>'
              echo '<script>const f=()=>{document.title="["+t.value.replaceAll("\n","|")+"]"};t.oninput=f;f();t.setSelectionRange(0,0)</script>'
            } > "$WORK/page.html"
            setsid firefox --new-instance --profile "$WORK/profile" "file://$WORK/page.html" >/dev/null 2>&1 </dev/null &
            wait_pid -o -x -f ".*firefox.*--profile $WORK/profile .*" ;;
        writer)
            pgrep -x soffice.bin >/dev/null && die "LibreOffice is already running"
            printf '%s\n' "$TEXT" > "$WORK/text.txt"
            soffice "-env:UserInstallation=file://$WORK/profile" --headless --infilter="Text (encoded):UTF8" \
                --convert-to fodt:"OpenDocument Text Flat XML" --outdir "$WORK" "$WORK/text.txt" >/dev/null 2>&1
            [ -s "$WORK/text.fodt" ] || die "LibreOffice did not create the test document"
            setsid soffice "-env:UserInstallation=file://$WORK/profile" --nologo --norestore --nofirststartwizard \
                --writer "$WORK/text.fodt" >/dev/null 2>&1 </dev/null &
            wait_pid -n -x soffice.bin ;;
        konsole)
            setsid konsole --separate --hide-menubar --hide-tabbar -e sh -c "cat > $WORK/text.txt" >/dev/null 2>&1 </dev/null &
            wait_pid -n -f "^[^ ]*konsole .*$WORK/text.txt" ;;
    esac
    [ -n "$PID" ] || die "$APP did not start"
    local i
    for ((i = 0; i < 30; i++)); do
        [[ "$(activate "$PID")" == "PUNTO_ACTIVE $PID "* ]] && break
    done
    sleep 2   # the window is there; its content may still be loading
    focused
}

# The text of the application, lines joined with `|`.
read_text() {
    case $APP in
        firefox) caption | sed 's/^[^[]*\[//; s/\][^]]*$//' ;;
        kate) with $CTRL 31; sleep 1; paste -sd '|' "$WORK/text.txt" ;;
        writer)
            with $CTRL 31; sleep 2
            python3 -I - "$WORK/text.fodt" <<'PY'
import sys, xml.etree.ElementTree as E
T = '{urn:oasis:names:tc:opendocument:xmlns:text:1.0}'
def text(e):
    out = e.text or ''
    for c in e:
        out += {T + 'line-break': '\n', T + 's': ' ' * int(c.get(T + 'c', 1))}.get(c.tag, text(c)) + (c.tail or '')
    return out
body = E.parse(sys.argv[1]).getroot().find('.//{urn:oasis:names:tc:opendocument:xmlns:office:1.0}text')
print('\n'.join(text(p) for p in body.iter(T + 'p')).strip('\n').replace('\n', '|'))
PY
            ;;
    esac
}

# In LibreOffice the hotkeys change nothing, whether the word was selected with the keyboard or the mouse.
check_writer() {
    local modifier layouts="" before
    before=$(tr '\n' '|' <<< "$TEXT")
    for modifier in $SHIFT $ALT $CTRL; do
        focused; set_im keyboard-us
        to_line 1; keys $RIGHT $RIGHT $RIGHT; ydotool key $CTRL:1 $SHIFT:1 $RIGHT:1 $RIGHT:0 $SHIFT:0 $CTRL:0; sleep 0.4
        hotkey "$modifier"; layouts+="$(im) "
        # shellcheck disable=SC2086
        drag ${DRAG:-126 262 168}; [ "$modifier" = $SHIFT ] && shot selected
        hotkey "$modifier"; layouts+="$(im) "
    done
    shot result
    check "LibreOffice text is not changed (text)" "${before%|}" "$(to_line 1; keys 57 14; read_text)"
    check "LibreOffice text is not changed (layout)" "$(repeat keyboard-us 6 | tr '\n' ' ')" "$layouts"
}

check_document() {
    local line=1 modifier layouts=""
    for modifier in $SHIFT $ALT $CTRL; do
        focused; set_im keyboard-us
        select_word $line; hotkey "$modifier"; layouts+="$(im) "
        focused; set_im keyboard-us
        select_word $((line + 1)); hotkey "$modifier"; hotkey "$modifier"; layouts+="$(im) "
        line=$((line + 2))
    done
    focused; set_im keyboard-us
    select_two_lines 7; hotkey $SHIFT
    focused; set_im keyboard-us
    select_two_lines 9; hotkey $SHIFT; hotkey $SHIFT
    # Nothing selected: the letter typed after Alt+Pause must reach the text, not a menu.
    focused; set_im keyboard-us
    to_line 11; keys $END
    hotkey $ALT; keys 16
    sleep 0.5; shot result
    focused
    local got; got=$(read_text)
    echo "text: $got"
    local all; IFS='|' read -r -a all <<< "$got"
    local name="Selection is changed and restored in KDE applications ($APP"
    check "$name, convert)" "aa привет zz|aa ghbdtn zz" "${all[0]:-}|${all[1]:-}"
    check "$name, invert case)" "aa GHBDTN zz|aa ghbdtn zz" "${all[2]:-}|${all[3]:-}"
    check "$name, transliterate)" "aa гхбдтн zz|aa ghbdtn zz" "${all[4]:-}|${all[5]:-}"
    check "$name, layouts)" \
        "keyboard-ru keyboard-us keyboard-us keyboard-us keyboard-us keyboard-us " "$layouts"
    check "Selection over two lines is converted in KDE applications ($APP)" "привет|мир" "${all[6]:-}|${all[7]:-}"
    check "Two lines are restored ($APP)" "ghbdtn|vbh" "${all[8]:-}|${all[9]:-}"
    check "Firefox menu stays closed ($APP)" "endq" "${all[10]:-}"
}

# Moves the pointer to a position in the window, at most <tolerance> away.
point_at() { # <x> <y> <tolerance>
    local since x y cx cy dx dy i
    # The pointer is accelerated: half of the way from far away, small steps near the target.
    step() { if [ "${1#-}" -gt 12 ]; then echo $(($1 / 2)); else echo $((2 * (($1 > 0) - ($1 < 0)))); fi; }
    for ((i = 0; i < 25; i++)); do
        since=$(date '+%Y-%m-%d %H:%M:%S')
        kwin_js "const w=workspace.activeWindow; print('PUNTO_POS '+Math.round(w.clientGeometry.x)+' '+Math.round(w.clientGeometry.y)+' '+Math.round(workspace.cursorPos.x)+' '+Math.round(workspace.cursorPos.y));"
        read -r _ x y cx cy < <(journalctl --user --since "$since" --no-pager -o cat | grep -o 'PUNTO_POS.*' | tail -1)
        dx=$((x + $1 - cx)) dy=$((y + $2 - cy))
        [ ${dx#-} -le "$3" ] && [ ${dy#-} -le "$3" ] && return 0
        ydotool mousemove -x "$(step $dx)" -y "$(step $dy)"
    done
    die "the pointer did not reach $1,$2 (off by $dx,$dy)"
}

# Selects with the mouse from <x1>,<y> to <x2>,<y>.
drag() { # <x1> <y> <x2>
    local i
    point_at "$1" "$2" 3; focused
    ydotool click 0x40 >/dev/null; sleep 0.1
    for ((i = 0; i < 3; i++)); do ydotool mousemove -x 4 -y 0; sleep 0.08; done
    point_at "$3" "$2" 3
    ydotool click 0x80 >/dev/null; sleep 0.5
}

check_konsole() {
    set_im keyboard-us; focused
    type_text "ghbdtn"; sleep 0.4
    point_at 22 "${TOP:-56}" 4; focused
    ydotool click 0xC0 >/dev/null; ydotool click 0xC0 >/dev/null; sleep 0.7
    shot selected   # shows that the word is selected
    hotkey $SHIFT
    shot result
    local layout; layout=$(im)
    focused; set_im keyboard-us; keys 28; sleep 0.4
    check "Konsole prompt is not changed" "ghbdtn keyboard-us" "$(cat "$WORK/text.txt") $layout"
}

# Sourced by another live check: only the helpers are wanted.
[ "${BASH_SOURCE[0]}" = "$0" ] || return 0

case $APP in
    kate | firefox) ensure_ydotoold || exit 2; start_app; check_document ;;
    writer) ensure_ydotoold || exit 2; start_app; check_writer ;;
    konsole) ensure_ydotoold || exit 2; start_app; check_konsole ;;
    *) rm -rf "$WORK"; sed -n '2,14p' "$0"; exit 2 ;;
esac
exit $FAILED
