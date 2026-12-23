# What it does:
#   - installs Fcitx5, its Qt and GTK support and its settings window (asks for sudo, only for this step);
#   - selects Fcitx5 as the input method of KWin (System Settings -> Keyboard -> Virtual Keyboard);
#   - leaves English (US) as the only KDE keyboard layout: Fcitx5 switches the layouts from now on;
#   - makes one Fcitx5 group with keyboard-us (first) and keyboard-ru;
#   - sets the hotkeys Control+Space and Super+Space, and clears the hotkeys that switch groups;
#   - uses one layout for all windows, without a popup near the input field;
#   - shows US/RU flags in the tray, and the layout name in the screen centre when the layout changes.
#
# Run it as your normal user inside the Plasma session (not as root, not with sudo):
#   bash fcitx5-setup-<your distribution>.sh
# A file that has to change is first copied to ~/.config/fcitx5-setup-backup-<date>-<time>/. You can run the script again
# at any time: when everything is set up already, it changes nothing. It does not upgrade the system and does not install Punto.

set -euo pipefail

readonly STD_ENTRY=/usr/share/applications/org.fcitx.Fcitx5.desktop
readonly DOWNLOADS=https://github.com/pet-projects-devlab/punto/releases

step() { printf '\n==> %s\n' "$*"; }
warn() { printf 'Warning: %s\n' "$*" >&2; }
die() { printf 'Error: %s\n' "$*" >&2; exit 1; }

# ---------------------------------------------------------------------------------------------- parts of the distributions
# src/<distro>.sh sets PACKAGES and defines check_system and install_packages; it may replace the functions below.

extra_warnings() { :; }
extra_differs() { return 1; }   # is something of extra_setup missing?
extra_setup() { :; }

# --------------------------------------------------------------------------------------------------------------- the system

os_field() { # name: a field of /etc/os-release
    (. /etc/os-release 2>/dev/null; printf '%s' "${!1:-}")
}

check_common() {
    [ "$(id -u)" -ne 0 ] || die "run this script as your normal user, not as root and not with sudo."
    if ! command -v kwriteconfig6 >/dev/null || ! command -v kreadconfig6 >/dev/null; then
        die "KDE Plasma 6 is needed: kwriteconfig6 or kreadconfig6 was not found."
    fi
}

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
fcitx_runs() { pgrep -u "$(id -u)" -x fcitx5 >/dev/null; }
fcitx_runs_under_kwin() {
    local pid
    pid=$(pgrep -u "$(id -u)" -o -x fcitx5) || return 1
    [ "$(ps -o comm= -p "$(ps -o ppid= -p "$pid" | tr -d ' ')")" = kwin_wayland ]
}

# ------------------------------------------------------------------------------------------------------- files and backup

# The path in the backup folder is the path in the home folder; a file outside it goes to outside-home/ there.
backup() { # file
    local copy
    [ -e "$1" ] || return 0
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
        "$POPUP") ! cmp -s "$wanted" "$target" || [ ! -x "$target" ] ;;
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
    chmod +x "$POPUP"
}

# ------------------------------------------------------------------------------------------------------------ KDE settings

# English (US) only: with a second KDE layout both KDE and Fcitx5 would switch.
readonly KDE_LAYOUT=(Use=true LayoutList=us VariantList= DisplayNames=)

layout_value() { kreadconfig6 --file kxkbrc --group Layout --key "$1"; }

layout_differs() {
    local pair
    for pair in "${KDE_LAYOUT[@]}"; do
        [ "$(layout_value "${pair%%=*}")" = "${pair#*=}" ] || return 0
    done
    return 1
}

write_layout() {
    local pair
    layout_differs || return 0
    backup "$CFG/kxkbrc"
    for pair in "${KDE_LAYOUT[@]}"; do
        [ "$(layout_value "${pair%%=*}")" = "${pair#*=}" ] ||
            kwriteconfig6 --file kxkbrc --group Layout --key "${pair%%=*}" "${pair#*=}"
    done
    dbus-send --session --type=signal /Layouts org.kde.keyboard.reloadConfig 2>/dev/null || true
}

selected_entry() { kreadconfig6 --file kwinrc --group Wayland --key InputMethod; }

is_fcitx_entry() { case ${1,,} in *fcitx*) true ;; *) false ;; esac; }

select_entry() { # entry or nothing; a running KWin starts or stops the input method at once
    [ "$(selected_entry)" != "$1" ] || return 0
    backup "$CFG/kwinrc"
    kwriteconfig6 --notify --file kwinrc --group Wayland --key InputMethod "$1" 2>/dev/null || true
    # without a session bus the notification may fail
    [ "$(selected_entry)" = "$1" ] || kwriteconfig6 --file kwinrc --group Wayland --key InputMethod "$1"
}

# ------------------------------------------------------------------------------------------------------- stop and start

# Fcitx5 writes its profile when it ends, so it must not run while its files change. KWin starts and stops it.
stop_fcitx() {
    # The popup service asks Fcitx5 for the layout.
    systemctl --user stop fcitx5-layout-osd.service 2>/dev/null || true
    if is_fcitx_entry "$(selected_entry)"; then select_entry ""; fi
    if kwin_runs; then wait_for 10 fcitx_stopped || true; fi
    kill_fcitx
}
fcitx_stopped() { ! fcitx_runs; }
kill_fcitx() { # one that KWin did not start
    fcitx_runs || return 0
    pkill -u "$(id -u)" -x fcitx5 || true
    wait_for 5 fcitx_stopped || die "Fcitx5 does not stop. Log out, log in and start this script again."
}

wait_for() { # seconds, command
    local i
    for ((i = $1 * 4; i > 0; i--)); do
        "$2" && return 0
        sleep 0.25
    done
    return 1
}

# However the script ends after the installation, Fcitx5 is selected: without it there is no Russian layout.
finish() {
    local status=$?
    trap - EXIT
    trap '' HUP INT TERM PIPE       # a second Ctrl+C must not stop this part
    if [ "$status" -ne 0 ] && [ -n "${ENTRY:-}" ]; then
        select_entry "$ENTRY" || true
        start_service
        printf '\nError: the script stopped before the end. Fcitx5 is selected as the input method; run the script again.\n' >&2 || true
        [ ! -d "$BACKUP" ] || printf 'Previous files are saved in: %s\n' "$BACKUP" >&2 || true
    fi
    rm -rf "$STAGE"
    exit "$status"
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

# ---------------------------------------------------------------------------------------------------------- the wanted files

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

    wanted_file "$CFG/fcitx5/config" <<'EOF'
[Hotkey]
# Trigger keys also switch between the input methods of the group
EnumerateWithTriggerKeys=True

[Hotkey/TriggerKeys]
0=Control+space

[Hotkey/EnumerateForwardKeys]
0=Super+space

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

}

# ----------------------------------------------------------------------------------------------------------------- the run

anything_differs() {
    local i
    ! is_fcitx_entry "$(selected_entry)" || layout_differs || service_differs || extra_differs && return 0
    for i in "${!FILES[@]}"; do
        ! file_differs "$i" || return 0
    done
    return 1
}

final_message() {
    echo
    if fcitx_runs_under_kwin || { fcitx_runs && ! kwin_runs; }; then
        echo "$1 Fcitx5 is running."
        echo "Check: click into a text field (for example in Kate) and press Super+Space or Control+Space. The layout and the"
        echo "flag in the tray change, and the layout name appears in the screen centre."
        echo "Programs that were already open may need a restart."
    else
        echo "$1 Now log out and log in again: Fcitx5 starts with the Plasma session."
    fi
    if [ -d "$BACKUP" ]; then echo "Previous files are saved in: $BACKUP"; fi
    echo "Punto itself is a separate package: $DOWNLOADS"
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
    if ! anything_differs; then
        final_message "Everything is set up already, nothing was changed."
        return
    fi

    step "Stopping Fcitx5"
    stop_fcitx

    step "Writing the settings"
    write_layout
    write_files
    enable_service
    extra_setup

    step "Starting Fcitx5"
    # A program may have started it over D-Bus in the meantime. When that one ends, it writes its old profile.
    kill_fcitx
    write_files
    select_entry "$ENTRY"
    if kwin_runs; then wait_for 10 fcitx_runs || true; fi
    start_service
    final_message "Done."
}
