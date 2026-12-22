#!/usr/bin/env bash
# Live check of the number to words hotkey in a KDE Plasma Wayland session (scenarios of the requirement
# "Number to words works in KDE applications").
#
# Usage: tools/live/number-check.sh <kate|firefox>
#
# Works like selection-check.sh, whose helpers and needs it shares: types into a new window, reads the text
# back, prints PASS or FAIL per scenario, leaves a screenshot. Exit code 0 when everything passed.
# The application must not be running yet. Do not touch the keyboard or the mouse meanwhile.
case ${1:-} in
    kate | firefox) ;;
    *) sed -n '2,10p' "$0"; exit 2 ;;
esac
# shellcheck source-path=SCRIPTDIR source=selection-check.sh
source "$(dirname "$0")/selection-check.sh"

# The decimal separator of the locale the Fcitx5 of the session runs with.
separator() {
    local pid settings
    pid=$(pgrep -n -x -P "$(pgrep -o -x kwin_wayland)" fcitx5) || die "KWin runs no Fcitx5"
    mapfile -t settings < <(tr '\0' '\n' < "/proc/$pid/environ" | grep -E '^(LC_ALL|LC_NUMERIC|LANG)=')
    echo "locale of Fcitx5: ${settings[*]}" >&2
    env -i "${settings[@]}" locale decimal_point
}

# Selects <count> characters of line <line> after its first three.
select_part() { # <line> <count>
    # shellcheck disable=SC2046
    to_line "$1"; keys $RIGHT $RIGHT $RIGHT; with $SHIFT $(repeat $RIGHT "$2")
}
number_hotkey() {
    ydotool key $CTRL:1 $SHIFT:1 "$KEY_PAUSE:1" "$KEY_PAUSE:0" $SHIFT:0 $CTRL:0
    sleep 0.7   # an undo takes about 0.1 s
}

ensure_ydotoold || exit 2
SEPARATOR=$(separator) || exit 2
[ -n "$SEPARATOR" ] || die "no decimal separator"
echo "decimal separator: '$SEPARATOR'"
# The words, the words and their undo, the amount in English.
TEXT=$'aa 247-23 zz\naa 247-23 zz\naa $247'"${SEPARATOR}"$'23 zz\nend'
start_app
layouts=""
focused; set_im keyboard-ru
select_part 1 6; number_hotkey; layouts+="$(im) "
focused
select_part 2 6; number_hotkey; number_hotkey; layouts+="$(im) "
focused; set_im keyboard-us
select_part 3 7; number_hotkey; layouts+="$(im)"
shot result
focused
got=$(read_text)
echo "text: $got"
IFS='|' read -r -a all <<< "$got"
name="Number is written in words and restored in KDE applications ($APP"
check "$name, words)" "aa Двести сорок семь рублей 23 копейки zz" "${all[0]:-}"
check "$name, undo)" "aa 247-23 zz" "${all[1]:-}"
check "Amount with the separator of the system is written in KDE applications ($APP)" \
    "aa Two hundred forty-seven dollars 23 cents zz" "${all[2]:-}"
check "Rest of the text ($APP)" "end" "${all[3]:-}"
check "Layout is not switched ($APP)" "keyboard-ru keyboard-ru keyboard-us" "$layouts"
exit "$FAILED"
