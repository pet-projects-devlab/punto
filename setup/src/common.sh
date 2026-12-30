# What it does:
#   - installs Fcitx5, its Qt and GTK support and its settings window (asks for sudo, only for this step);
#{kde
#   - selects Fcitx5 as the input method of KWin (System Settings -> Keyboard -> Virtual Keyboard);
#   - leaves English (US) as the only KDE keyboard layout, and removes the keyboard options and changed shortcuts with which KDE
#     switches layouts: Fcitx5 switches them from now on;
#}kde
#   - makes one Fcitx5 group with keyboard-us (first) and keyboard-ru;
#   - sets the hotkeys Left Ctrl+Left Shift (in either order) and Super+Space, and clears the hotkeys that switch groups and the
#     one on Left Shift alone;
#   - uses one layout for all windows, without a popup near the input field;
#{kde
#   - shows US/RU flags in the tray, and the layout name in the screen centre when the layout changes;
#   - when Punto is installed and the running Fcitx5 has not loaded it, starts Fcitx5 again and starts the tray program of Punto.
# A new login is needed only when Fcitx5 does not run at the end, for example outside a Wayland session; the script says so.
#}kde
#
#{kde
# Run it as your normal user inside the Plasma session (not as root, not with sudo):
#   bash fcitx5-setup-<your distribution>.sh
#}kde
# A file that has to change is first copied to ~/.config/fcitx5-setup-backup-<date>-<time>/. You can run the script again
# at any time: when everything is set up already, it changes nothing. It does not upgrade the system and does not install Punto.

set -euo pipefail

#{kde
readonly STD_ENTRY=/usr/share/applications/org.fcitx.Fcitx5.desktop
#}kde
readonly DOWNLOADS=https://github.com/pet-projects-devlab/punto/releases
readonly PUNTO_ADDON=/usr/share/fcitx5/addon/punto.conf

# The hotkeys that switch the layout. Fcitx5 names a hotkey of modifiers by the key pressed last, hence one entry for each order.
readonly TRIGGER_KEYS=(Control+Shift_L Shift+Control_L)
readonly FORWARD_KEYS=(Super+space)
readonly HOTKEY_NAMES="Left Ctrl+Shift or Super+Space"

step() { printf '\n==> %s\n' "$*"; }
warn() { printf 'Warning: %s\n' "$*" >&2; }
die() { printf 'Error: %s\n' "$*" >&2; exit 1; }

#{kde
# ---------------------------------------------------------------------------------------------- parts of the distributions
# src/<distro>.sh sets PACKAGES and defines check_system and install_packages; it may replace the functions below.

extra_warnings() { :; }
extra_differs() { return 1; }   # is something of extra_setup missing?
extra_setup() { :; }
extra_final() { :; }             # more lines of the closing message

#}kde
# --------------------------------------------------------------------------------------------------------------- the system

os_field() { # name: a field of /etc/os-release
    (. /etc/os-release 2>/dev/null; printf '%s' "${!1:-}")
}

check_common() {
    [ "$(id -u)" -ne 0 ] || die "run this script as your normal user, not as root and not with sudo."
#{kde
    if ! command -v kwriteconfig6 >/dev/null || ! command -v kreadconfig6 >/dev/null; then
        die "KDE Plasma 6 is needed: kwriteconfig6 or kreadconfig6 was not found."
    fi
#}kde
}

#{kde
check_variables() {
    local name
    [ "${XDG_SESSION_TYPE:-}" = wayland ] || return 0
    for name in GTK_IM_MODULE QT_IM_MODULE; do
        [ -n "${!name:-}" ] || continue
        warn "$name=${!name} is set in this Wayland session. Programs then do not use the input method of KWin, and Punto may not
  work in them. Remove it where it is set, for example in ~/.config/environment.d, ~/.profile or /etc/environment."
    done
}

kwin_runs() { pgrep -u "$(id -u)" -x kwin_wayland >/dev/null; }
#}kde
fcitx_runs() { pgrep -u "$(id -u)" -x fcitx5 >/dev/null; }
#{kde
fcitx_runs_under_kwin() {
    local pid
    pid=$(pgrep -u "$(id -u)" -o -x fcitx5) || return 1
    [ "$(ps -o comm= -p "$(ps -o ppid= -p "$pid" | tr -d ' ')")" = kwin_wayland ]
}
#}kde

# ------------------------------------------------------------------------------------------------------- files and backup

# The path in the backup folder is the path in the home folder; a file outside it goes to outside-home/ there.
NO_BACKUP=     # set while Fcitx5 is only started again, which ends with the settings as they were
backup() { # file
    local copy
    [ -z "$NO_BACKUP" ] && [ -e "$1" ] || return 0
    case $1 in
        "$HOME"/*) copy=$BACKUP/${1#"$HOME"/} ;;
        *) copy=$BACKUP/outside-home/${1#/} ;;
    esac
    [ ! -e "$copy" ] || return 0        # keep the state before the run
    mkdir -p "$(dirname "$copy")"
    cp -pL "$1" "$copy"
}

# The wanted files are collected first and written only when they differ.
FILES=()
wanted_file() { # target; the content comes from the standard input
    FILES+=("$1")
    cat >"$STAGE/${#FILES[@]}"
}
wanted_copy() { printf '%s/%s' "$STAGE" "$(($1 + 1))"; }   # index in FILES

# An INI file of Fcitx5 as lines "value<TAB>section<TAB>key=value" and "list<TAB>section" (a section or an empty value).
# Fcitx5 writes a value that equals its default as the comment "# key=value".
ini_lines() {
    awk '/^\[.*\]$/ { section = substr($0, 2, length($0) - 2); print "list\t" section; next }
        { sub(/^# ?/, ""); at = index($0, "="); if (!at) next }
        at == length($0) { print "list\t" section "/" substr($0, 1, at - 1); next }
        { print "value\t" section "\t" $0 }' "$1"
}
ini_values() { ini_lines "$1" | grep '^value' | sort; }

# The profile must have the same groups and layouts.
same_profile() { [ "$(ini_values "$1")" = "$(ini_values "$2")" ]; }

# Every value of ours must be there, and a list we leave empty must be empty. Other settings are the user's.
same_config() { # ours, installed
    local ours theirs kind section value
    ours=$(ini_lines "$1")
    theirs=$(ini_lines "$2")
    while IFS=$'\t' read -r kind section value; do
        if [ "$kind" = value ]; then
            grep -qxF -- "$kind"$'\t'"$section"$'\t'"$value" <<<"$theirs" || return 1
        elif ! grep -qF -- $'value\t'"$section"$'\t' <<<"$ours"; then
            grep -qxF -- "$kind"$'\t'"$section" <<<"$theirs" || return 1
            ! grep -qF -- $'value\t'"$section"$'\t' <<<"$theirs" || return 1
        fi
    done <<<"$ours"
}

file_differs() { # index in FILES
    local target=${FILES[$1]} wanted
    wanted=$(wanted_copy "$1")
    [ -e "$target" ] || return 0
    case $target in
        "$CFG/fcitx5/profile") ! same_profile "$wanted" "$target" ;;
        "$CFG/fcitx5/config") ! same_config "$wanted" "$target" ;;
#{kde
        "$POPUP") ! cmp -s "$wanted" "$target" || [ ! -x "$target" ] ;;
#}kde
        *) ! cmp -s "$wanted" "$target" ;;
    esac
}

write_files() {
    local i target
    for i in "${!FILES[@]}"; do
        file_differs "$i" || continue
        target=${FILES[$i]}
        backup "$target"
        mkdir -p "$(dirname "$target")"
        cat "$(wanted_copy "$i")" >"$target"
    done
#{kde
    chmod +x "$POPUP"
#}kde
}

#{kde
# ------------------------------------------------------------------------------------------------------------ KDE settings

setting() { kreadconfig6 --file "$1" --group "$2" --key "$3"; } # file, group, key

# The notification of KConfig once more. kwriteconfig6 sometimes ends before its own one is sent, mostly on a busy system, and KWin
# then never learns of the change. A second one does no harm.
announce() { # file, group, key
    local bytes
    read -ra bytes <<<"$(printf '%s' "$3" | od -An -v -tu1 | tr '\n' ' ')"
    busctl --user emit "/$1" org.kde.kconfig.notify ConfigChanged 'a{saay}' 1 "$2" 1 "${#bytes[@]}" "${bytes[@]}" >/dev/null 2>&1 || true
}

write_setting() { # file, group, key, value; tells the running programs
    kwriteconfig6 --notify --file "$1" --group "$2" --key "$3" "$4" 2>/dev/null || true
    # without a session bus the notification may fail
    [ "$(setting "$1" "$2" "$3")" = "$4" ] || kwriteconfig6 --file "$1" --group "$2" --key "$3" "$4"
    announce "$1" "$2" "$3"
}

# English (US) only: with a second KDE layout both KDE and Fcitx5 would switch.
readonly KDE_LAYOUT=(Use=true LayoutList=us VariantList= DisplayNames=)

layout_value() { setting kxkbrc Layout "$1"; }

# An option such as grp:ctrl_shift_toggle keeps the second key from Fcitx5, even with a single KDE layout.
layout_options() { layout_value Options | tr ',' '\n' | sed 's/^[[:space:]]*//; s/[[:space:]]*$//; /^$/d'; }
switch_options() { layout_options | sed -n '/^grp:/p' | paste -sd, -; }
other_options() { layout_options | sed '/^grp:/d' | paste -sd, -; }

layout_differs() {
    local pair
    for pair in "${KDE_LAYOUT[@]}"; do
        [ "$(layout_value "${pair%%=*}")" = "${pair#*=}" ] || return 0
    done
    [ -n "$(switch_options)" ]
}

write_layout() {
    local pair removed
    layout_differs || return 0
    backup "$CFG/kxkbrc"
    for pair in "${KDE_LAYOUT[@]}"; do
        [ "$(layout_value "${pair%%=*}")" = "${pair#*=}" ] || write_setting kxkbrc Layout "${pair%%=*}" "${pair#*=}"
    done
    removed=$(switch_options)
    if [ -n "$removed" ]; then
        write_setting kxkbrc Layout Options "$(other_options)"
        echo "Removed from the KDE keyboard settings: ${removed//,/, }"
    fi
    # KWin 6.3 does not watch the file, it listens only to this signal.
    dbus-send --session --type=signal /Layouts org.kde.keyboard.reloadConfig 2>/dev/null || true
}

# The shortcuts of the KDE layout switcher: next layout, last used layout and one for each layout, whose names are translated.
# An entry is "keys,default keys,name"; a comma inside is "\,", and a tab separates several combinations.
readonly SWITCHER='KDE Keyboard Layout Switcher'
readonly SHORTCUT_ENTRY='^(([^\,]|\\.)*),(([^\,]|\\.)*)(,.*)?$'

shortcut_names() {
    [ -e "$CFG/kglobalshortcutsrc" ] || return 0
    awk -v group="[$SWITCHER]" '/^\[/ { inside = $0 == group; next }
        inside && /=/ && !/^_k_friendly_name=/ { sub(/=.*/, ""); print }' "$CFG/kglobalshortcutsrc"
}

changed_keys() { # name: prints the keys when the user changed them; fails for the default and for no keys
    [[ "$(setting kglobalshortcutsrc "$SWITCHER" "$1")" =~ $SHORTCUT_ENTRY ]] || return 1
    case ${BASH_REMATCH[1]} in '' | none | "${BASH_REMATCH[3]}") return 1 ;; esac
    printf '%s' "${BASH_REMATCH[1]}"
}
shortcut_unchanged() { ! changed_keys "$1" >/dev/null; }

shortcuts_differ() {
    local name names
    mapfile -t names < <(shortcut_names)
    for name in "${names[@]}"; do
        shortcut_unchanged "$name" || return 0
    done
    return 1
}

# KWin holds the shortcuts in memory and writes the file, so the shortcut service has to change them.
clear_over_bus() { # name
    busctl --user --auto-start=no --timeout=3 call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel setForeignShortcutKeys 'asa(ai)' \
        4 "$SWITCHER" "$1" 'Keyboard Layout Switcher' "$1" 0 >/dev/null 2>&1 &&
        wait_for 3 shortcut_unchanged "$1"
}

clear_in_file() { # name
    [[ "$(setting kglobalshortcutsrc "$SWITCHER" "$1")" =~ $SHORTCUT_ENTRY ]] || return 0
    kwriteconfig6 --file kglobalshortcutsrc --group "$SWITCHER" --key "$1" "none,${BASH_REMATCH[3]}${BASH_REMATCH[5]}" || true
}

# The keys as a person writes them. A shortcut of modifiers alone has a "+" at its end.
readable_keys() { sed -E 's/\\,/,/g; s/([A-Za-z])\+(\t|$)/\1\2/g; s/\t/, /g' <<<"$1"; }

clear_shortcuts() {
    local name names keys
    mapfile -t names < <(shortcut_names)
    for name in "${names[@]}"; do
        keys=$(changed_keys "$name") || continue
        backup "$CFG/kglobalshortcutsrc"
        clear_over_bus "$name" || clear_in_file "$name"
        keys=$(readable_keys "$keys")
        if shortcut_unchanged "$name"; then
            echo "Removed the KDE shortcut \"$name\": $keys"
        else
            warn "the KDE shortcut \"$name\" ($keys) was not removed. Clear it in System Settings -> Keyboard."
        fi
    done
}

selected_entry() { setting kwinrc Wayland InputMethod; }

is_fcitx_entry() { case ${1,,} in *fcitx*) true ;; *) false ;; esac; }

select_entry() { # entry or nothing; a running KWin starts or stops the input method at once
    [ "$(selected_entry)" != "$1" ] || return 0
    backup "$CFG/kwinrc"
    write_setting kwinrc Wayland InputMethod "$1"
}

#}kde
# ------------------------------------------------------------------------------------------------------- stop and start

#{kde
# Fcitx5 writes its profile when it ends, so it must not run while its files change. KWin starts and stops it.
stop_fcitx() {
    # The popup service asks Fcitx5 for the layout.
    systemctl --user stop fcitx5-layout-osd.service 2>/dev/null || true
    if is_fcitx_entry "$(selected_entry)"; then select_entry ""; fi
    if kwin_runs; then wait_for 10 fcitx_stopped || true; fi
    kill_fcitx
}
start_fcitx() {
    select_entry "$ENTRY"
    if kwin_runs && wait_for 10 fcitx_runs && [ -e "$PUNTO_ADDON" ]; then
        wait_for 5 punto_known || true      # the process runs some time before it answers
    fi
    start_service
}
#}kde
fcitx_stopped() { ! fcitx_runs; }
#{kde
kill_fcitx() { # one that KWin did not start
    fcitx_runs || return 0
    pkill -u "$(id -u)" -x fcitx5 || true
    wait_for 5 fcitx_stopped || die "Fcitx5 does not stop. Log out, log in and start this script again."
}

#}kde
wait_for() { # seconds, command with its arguments
    local i
    for ((i = $1 * 4; i > 0; i--)); do
        "${@:2}" && return 0
        sleep 0.25
    done
    return 1
}

LOAD_PUNTO=false    # Punto is installed, but the Fcitx5 that ran before the script did not know it

#{kde
# However the script ends after the installation, Fcitx5 is selected: without it there is no Russian layout.
finish() {
    local status=$?
    trap - EXIT
    trap '' HUP INT TERM PIPE       # a second Ctrl+C must not stop this part
    if [ "$status" -ne 0 ] && [ -n "${ENTRY:-}" ]; then
        select_entry "$ENTRY" || true
        start_service
        printf '\nError: the script stopped before the end. Fcitx5 is selected as the input method; run the script again.\n' >&2 || true
        ! "$LOAD_PUNTO" || printf 'If the icon of Punto is not in the tray then, start Punto from the application menu.\n' >&2 || true
        [ ! -d "$BACKUP" ] || printf 'Previous files are saved in: %s\n' "$BACKUP" >&2 || true
    fi
    rm -rf "$STAGE"
    exit "$status"
}

# Plasma does not notice new icons when the folder hicolor existed at its start. The signal makes it read the folders again. It has
# to come before Fcitx5 starts: an icon that the tray did not find stays an empty place.
refresh_icons() {
    dbus-send --session --type=signal /KIconLoader org.kde.KIconLoader.iconChanged int32:0 2>/dev/null || true
}

#}kde
# ----------------------------------------------------------------------------------------------------------- an installed Punto

# Whether Punto is enabled in the running Fcitx5: "true", "false", or nothing when that Fcitx5 does not know Punto.
# An addon in the answer is ["punto","name","comment",category,configurable,enabled,...].
punto_state() {
    busctl --user --auto-start=no --timeout=3 --json=short call org.fcitx.Fcitx5 /controller \
        org.fcitx.Fcitx.Controller1 GetAddonsV2 2>/dev/null |
        sed -nE 's/.*\["punto",("([^"\]|\\.)*",){2}[0-9]+,(true|false),(true|false).*/\4/p' || true
}
punto_known() { [ -n "$(punto_state)" ]; }

# Fcitx5 looks for new addons only when it starts.
punto_unknown() { [ -e "$PUNTO_ADDON" ] && { ! fcitx_runs || ! punto_known; }; }

reload_fcitx() {
    NO_BACKUP=yes
    stop_fcitx
    start_fcitx
}

#{kde
# Only after Fcitx5 loaded Punto for the first time: the program turns Punto on, also when the user had ended it.
start_punto() {
    kwin_runs && command -v punto >/dev/null && [ "$(punto_state)" = true ] || return 0
    ! pgrep -u "$(id -u)" -x punto >/dev/null || return 0
    systemd-run --user --quiet --collect punto 2>/dev/null || warn "the tray program did not start. Start Punto from the application menu."
}

# -------------------------------------------------------------------------------------------------- the popup user service

service_differs() { ! [ "$WANTS" -ef "$UNIT" ]; }

# The link is what "systemctl --user enable" makes; made by hand it also works without a user service manager.
enable_service() {
    if service_differs; then
        mkdir -p "$(dirname "$WANTS")"
        ln -sfn "$UNIT" "$WANTS"
    fi
    systemctl --user daemon-reload 2>/dev/null || true
}

start_service() {
    ! systemctl --user -q is-active graphical-session.target 2>/dev/null ||
        systemctl --user restart fcitx5-layout-osd.service 2>/dev/null || true
}

#}kde
# ---------------------------------------------------------------------------------------------------------- the wanted files

key_list() { # keys: the entries of a hotkey in the settings of Fcitx5
    local i=0 key
    for key in "$@"; do
        echo "$i=$key"
        i=$((i + 1))
    done
}

collect_files() {
    local icons=$DATA/icons/hicolor/scalable/apps methods=$DATA/fcitx5/inputmethod

    wanted_file "$CFG/fcitx5/profile" <<'EOF'
[Groups/0]
# Group Name
Name="Группа 1"
# Layout
Default Layout=us
# Default Input Method
DefaultIM=keyboard-ru

[Groups/0/Items/0]
# Name
Name=keyboard-us
# Layout
Layout=

[Groups/0/Items/1]
# Name
Name=keyboard-ru
# Layout
Layout=

[GroupOrder]
0="Группа 1"
EOF

    wanted_file "$CFG/fcitx5/config" <<EOF
[Hotkey]
# Trigger keys also switch between the input methods of the group
EnumerateWithTriggerKeys=True
# Milliseconds: a hotkey of modifiers that is held longer does nothing
ModifierOnlyKeyTimeout=600

[Hotkey/TriggerKeys]
$(key_list "${TRIGGER_KEYS[@]}")

# By default Left Shift alone switches from the second layout to the first
[Hotkey/AltTriggerKeys]

[Hotkey/EnumerateForwardKeys]
$(key_list "${FORWARD_KEYS[@]}")

[Hotkey/EnumerateGroupForwardKeys]

[Hotkey/EnumerateGroupBackwardKeys]

[Behavior]
ShowInputMethodInformation=False
showInputMethodInformationWhenFocusIn=False
# One layout for all windows
ShareInputState=All
EOF

    wanted_file "$icons/punto-flag-ru.svg" <<'EOF'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <clipPath id="c"><rect x="1" y="5" width="22" height="14" rx="1.5"/></clipPath>
  <g clip-path="url(#c)">
    <rect x="1" y="5" width="22" height="4.67" fill="#ffffff"/>
    <rect x="1" y="9.67" width="22" height="4.67" fill="#0039a6"/>
    <rect x="1" y="14.33" width="22" height="4.67" fill="#d52b1e"/>
  </g>
  <rect x="1.25" y="5.25" width="21.5" height="13.5" rx="1.4" fill="none" stroke="#000" stroke-opacity="0.35" stroke-width="0.5"/>
</svg>
EOF

    wanted_file "$icons/punto-flag-us.svg" <<'EOF'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <clipPath id="c"><rect x="1" y="5" width="22" height="14" rx="1.5"/></clipPath>
  <g clip-path="url(#c)">
    <rect x="1" y="5" width="22" height="14" fill="#ffffff"/>
    <rect x="1" y="5.000" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="7.154" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="9.308" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="11.462" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="13.615" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="15.769" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="17.923" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="5" width="9.6" height="7.54" fill="#3c3b6e"/>
    <g fill="#ffffff">
      <circle cx="2.2" cy="6.1" r="0.45"/><circle cx="4.6" cy="6.1" r="0.45"/><circle cx="7.0" cy="6.1" r="0.45"/><circle cx="9.4" cy="6.1" r="0.45"/>
      <circle cx="2.2" cy="7.9" r="0.45"/><circle cx="4.6" cy="7.9" r="0.45"/><circle cx="7.0" cy="7.9" r="0.45"/><circle cx="9.4" cy="7.9" r="0.45"/>
      <circle cx="2.2" cy="9.7" r="0.45"/><circle cx="4.6" cy="9.7" r="0.45"/><circle cx="7.0" cy="9.7" r="0.45"/><circle cx="9.4" cy="9.7" r="0.45"/>
      <circle cx="2.2" cy="11.5" r="0.45"/><circle cx="4.6" cy="11.5" r="0.45"/><circle cx="7.0" cy="11.5" r="0.45"/><circle cx="9.4" cy="11.5" r="0.45"/>
    </g>
  </g>
  <rect x="1.25" y="5.25" width="21.5" height="13.5" rx="1.4" fill="none" stroke="#000" stroke-opacity="0.35" stroke-width="0.5"/>
</svg>
EOF

    wanted_file "$methods/keyboard-us.conf" <<'EOF'
[InputMethod]
Name=English (US)
Name[ru]=Английская (США)
Icon=punto-flag-us
Label=en
LangCode=en
Addon=keyboard
Configurable=True
EOF

    wanted_file "$methods/keyboard-ru.conf" <<'EOF'
[InputMethod]
Name=Russian
Name[ru]=Русская
Icon=punto-flag-ru
Label=ru
LangCode=ru
Addon=keyboard
Configurable=True
EOF

#{kde
    # Plasma shows its layout popup only when KDE itself switches the layout. With Fcitx5 the KDE layout never changes, so a
    # small user service watches Fcitx5 and asks Plasma for the same popup.
    wanted_file "$POPUP" <<'EOF'
#!/usr/bin/env bash
# Shows the Plasma layout popup in the screen centre when Fcitx5 switches the keyboard layout,
# like Plasma does on its own layout switch. Started by fcitx5-layout-osd.service.

# --auto-start=no: never let D-Bus start Fcitx5 by itself. Only KWin may start it,
# otherwise Fcitx5 runs without the Wayland input method connection and typing breaks.
fcitx() {
  busctl --user --auto-start=no --json=short call org.fcitx.Fcitx5 /controller \
    org.fcitx.Fcitx.Controller1 "$1" 2>/dev/null
}
current() { fcitx CurrentInputMethod | sed -n 's/^{"type":"s","data":\["\(.*\)"\]}$/\1/p'; }
label() {
  fcitx AvailableInputMethods | grep -o "\[\"$1\",\"[^\"]*\"" | head -n 1 |
    sed 's/^\["[^"]*","//; s/"$//'
}
show() {
  busctl --user --auto-start=no call org.kde.plasmashell /org/kde/osdService \
    org.kde.osdService kbdLayoutChanged s "$1" >/dev/null 2>&1
}

last="$(current)"
# The Fcitx5 tray icon emits NewIcon on every layout switch.
dbus-monitor --session \
  "type='signal',interface='org.kde.StatusNotifierItem',member='NewIcon'" 2>/dev/null |
while read -r line; do
  case "$line" in *member=NewIcon*) ;; *) continue ;; esac
  im="$(current)"
  [ -n "$im" ] || continue                      # no focused input field
  if [ -z "$last" ]; then last="$im"; continue; fi
  [ "$im" != "$last" ] || continue              # icon changed, layout did not
  last="$im"
  name="$(label "$im")"
  show "${name:-$im}"
done
EOF

    wanted_file "$UNIT" <<'EOF'
[Unit]
Description=Plasma popup on Fcitx5 keyboard layout switch
PartOf=graphical-session.target
After=graphical-session.target

[Service]
ExecStart=%h/.local/bin/fcitx5-layout-osd
Restart=always
RestartSec=3

[Install]
WantedBy=graphical-session.target
EOF

#}kde
}

# ----------------------------------------------------------------------------------------------------------------- the run

anything_differs() {
    local i
#{kde
    ! is_fcitx_entry "$(selected_entry)" || layout_differs || shortcuts_differ || service_differs || extra_differs && return 0
#}kde
    for i in "${!FILES[@]}"; do
        ! file_differs "$i" || return 0
    done
    return 1
}

#{kde
final_message() {
    echo
    if fcitx_runs_under_kwin || { fcitx_runs && ! kwin_runs; }; then
        echo "$1 Fcitx5 is running."
        echo "Check: click into a text field (for example in Kate) and press $HOTKEY_NAMES. The layout and"
        echo "the flag in the tray change, and the layout name appears in the screen centre."
        echo "Programs that were already open may need a restart."
    else
        echo "$1 Now log out and log in again: Fcitx5 starts with the Plasma session."
    fi
    if [ -d "$BACKUP" ]; then echo "Previous files are saved in: $BACKUP"; fi
    echo "Punto itself is a separate package: $DOWNLOADS"
    if [ ! -e "$PUNTO_ADDON" ]; then
        echo "After you install it, run this script again, or log out and log in."
    elif fcitx_runs && punto_unknown; then
        echo "It is installed, but Fcitx5 has not loaded it yet. Log out and log in again."
    fi
    extra_final
}

main() {
    check_system
    check_common
    check_variables
    extra_warnings

    export DBUS_SESSION_BUS_ADDRESS="${DBUS_SESSION_BUS_ADDRESS:-unix:path=/run/user/$(id -u)/bus}"
    CFG=${XDG_CONFIG_HOME:-$HOME/.config}
    DATA=${XDG_DATA_HOME:-$HOME/.local/share}
    BACKUP=$HOME/.config/fcitx5-setup-backup-$(date +%Y%m%d-%H%M%S)
    POPUP=$HOME/.local/bin/fcitx5-layout-osd
    UNIT=$CFG/systemd/user/fcitx5-layout-osd.service
    WANTS=$CFG/systemd/user/graphical-session.target.wants/fcitx5-layout-osd.service

    step "Installing packages: ${PACKAGES[*]}"
    install_packages

    # An entry of Fcitx5 that the user selected stays.
    local entry
    entry=$(selected_entry)
    is_fcitx_entry "$entry" || entry=$STD_ENTRY
    STAGE=$(mktemp -d)
    ENTRY=$entry
    trap finish EXIT
    trap 'exit 129' HUP
    trap 'exit 130' INT
    trap 'exit 143' TERM
    trap 'exit 141' PIPE    # the reader of the output ended

    step "Comparing the settings"
    collect_files
    ! punto_unknown || LOAD_PUNTO=true
    if ! anything_differs; then
        if "$LOAD_PUNTO" && kwin_runs; then
            step "Starting Fcitx5 again to load Punto"
            reload_fcitx
            start_punto
        fi
        final_message "Everything is set up already, no setting was changed."
        return
    fi

    step "Stopping Fcitx5"
    stop_fcitx

    step "Writing the settings"
    clear_shortcuts     # before the layouts: KWin forgets the shortcut of a layout together with the layout
    write_layout
    write_files
    enable_service
    extra_setup

    step "Starting Fcitx5"
    # A program may have started it over D-Bus in the meantime. When that one ends, it writes its old profile.
    kill_fcitx
    write_files
    refresh_icons
    start_fcitx
    if "$LOAD_PUNTO"; then start_punto; fi
    final_message "Done."
}
#}kde
