#{kde
# What it does:
#   - installs Fcitx5, its Qt and GTK support and its settings window (asks for sudo, only for this step);
#   - selects Fcitx5 as the input method of KWin (System Settings -> Keyboard -> Virtual Keyboard);
#   - leaves English (US) as the only KDE keyboard layout, and removes everything with which KDE itself switches layouts: the keyboard
#     options, also those set for the whole system, and all shortcuts of its layout switcher. Files outside your home folder stay;
#   - makes one Fcitx5 group with keyboard-us (first) and keyboard-ru;
#   - sets the hotkeys Left Ctrl+Left Shift (in either order) and Super+Space as a global shortcut of KDE that tells Fcitx5 to switch,
#     so they work everywhere in the Plasma session, and clears the hotkeys of Fcitx5 itself. Keys that another KDE action has stay there;
#   - adds a small keyboard option to ~/.config/xkb, so that on Wayland the right Ctrl and Shift do not switch when they are pressed
#     second. In an X11 session they do;
#   - uses one layout for all windows, without a popup near the input field;
#   - shows US/RU flags in the tray, and the layout name in the screen centre when the layout changes;
#   - when Punto is installed and the running Fcitx5 has not loaded it, starts Fcitx5 again and starts the tray program of Punto.
# A new login is needed when Fcitx5 does not run at the end, for example outside a Wayland session, and after the first run for the right
# Ctrl and Shift; the script says so.
#
# The hotkeys are in System Settings -> Keyboard -> Shortcuts under "Switch the layout of Fcitx5". To remove them, clear the keys there and
# delete ~/.local/share/kglobalaccel/fcitx5-switch-layout.desktop; then give Fcitx5 hotkeys of its own in its settings window.
# The scripts for Hyprland write the same Fcitx5 settings with hotkeys of Fcitx5. When you use both desktops, the last run wins: after the
# one for Hyprland a press in Plasma switches twice, after this one Hyprland has no hotkey. Run the one for the desktop you use.
#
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

#{hyprland
# The hotkeys that switch the layout. Fcitx5 names a hotkey of modifiers by the key pressed last, hence one entry for each order.
readonly TRIGGER_KEYS=(Control+Shift_L Shift+Control_L)
readonly FORWARD_KEYS=(Super+space)
readonly HOTKEY_NAMES="Left Ctrl+Shift or Super+Space"
#}hyprland
#{kde
# The hotkeys belong to a shortcut of KDE. Fcitx5 has them only when KDE does not take them: with both, one press switches twice. Fcitx5
# names a hotkey of modifiers by the key pressed last, hence one entry for each order.
readonly KEPT_TRIGGER_KEYS=(Control+Shift_L Shift+Control_L)
readonly KEPT_FORWARD_KEYS=(Super+space)
TRIGGER_KEYS=()
FORWARD_KEYS=()

# The two combinations: name, text in the files of KDE, and the codes of Qt under which a shortcut may hold it. The first code is the one to
# register: Plasma 6.3 and 6.6 cannot read back the other one of Ctrl+Shift after a new login.
readonly KEY_NAMES=("Left Ctrl+Left Shift" "Super+Space")
readonly KEY_TEXTS=(Ctrl+Shift Meta+Space)
readonly KEY_CODES=("$((0x05000020)) $((0x06000000))" "$((0x10000020))")
readonly SHORTCUT=fcitx5-switch-layout.desktop
readonly SHORTCUT_NAME="Switch the layout of Fcitx5"
#}kde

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

#{kde
# KDE rewrites some files with the same content in the end. Their copies are of no use.
tidy_backup() {
    local copy original
    [ -d "$BACKUP" ] || return 0
    while IFS= read -r -d '' copy; do
        original=${copy#"$BACKUP"/}
        case $original in outside-home/*) original=/${original#outside-home/} ;; *) original=$HOME/$original ;; esac
        ! cmp -s "$copy" "$original" || rm -f "$copy"
    done < <(find "$BACKUP" -type f -print0)
    find "$BACKUP" -depth -type d -empty -delete
}

#}kde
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

option_list() { tr ',' '\n' <<<"$1" | sed 's/^[[:space:]]*//; s/[[:space:]]*$//; /^$/d'; }   # one option in each line
user_options() { option_list "$(layout_value Options)"; }

# The options for the whole system, from /etc. KWin uses them, and not those of the user, until ResetOldOptions is true.
system_options() {
    local options=${XKB_DEFAULT_OPTIONS:-}
    [ -n "$options" ] || options=$(systemctl --user show-environment 2>/dev/null | sed -n "s/^XKB_DEFAULT_OPTIONS=//p" | sed "s/^\\$'\\(.*\\)'\$/\\1/")
    [ -n "$options" ] || options=$(LC_ALL=C localectl status 2>/dev/null | sed -n 's/^ *X11 Options: *//p')
    option_list "$options"
}
system_options_act() { [ "$(layout_value ResetOldOptions)" != true ]; }

# An option such as grp:ctrl_shift_toggle keeps the second key from the hotkeys, even with a single KDE layout.
switch_options() {
    user_options | sed -n '/^grp:/p'
    ! system_options_act || system_options | sed -n '/^grp:/s/$/ (set for the whole system)/p'
}
# What stays: the options that act now or are in the settings of the user.
other_options() {
    { ! system_options_act || system_options; user_options; } | sed "/^grp:/d; /^$LEFT_OPTION\$/d" | awk '!seen[$0]++'
}
# An option that gives the right Ctrl or Shift another function; lv3:switch and altwin:ctrl_alt_win do it too. Ours would undo it.
right_key_option() { other_options | grep -m 1 -E '^shift:|rctrl|rctl|rshift|^lv3:switch$|^altwin:ctrl_alt_win$' || true; }

takes_over_options() { # must the settings of the user replace those of the system?
    system_options_act && { left_option_wanted || system_options | grep '^grp:' >/dev/null; }
}
new_options() { # for the settings of the user
    if system_options_act && ! takes_over_options; then
        user_options | sed "/^grp:/d; /^$LEFT_OPTION\$/d"
    else
        other_options
        ! left_option_wanted || echo "$LEFT_OPTION"
    fi
}
options_differ() { takes_over_options || [ "$(user_options)" != "$(new_options)" ]; }

layout_differs() {
    local pair
    for pair in "${KDE_LAYOUT[@]}"; do
        [ "$(layout_value "${pair%%=*}")" = "${pair#*=}" ] || return 0
    done
    options_differ
}

write_layout() {
    local pair removed options reset
    layout_differs || return 0
    backup "$CFG/kxkbrc"
    for pair in "${KDE_LAYOUT[@]}"; do
        [ "$(layout_value "${pair%%=*}")" = "${pair#*=}" ] || write_setting kxkbrc Layout "${pair%%=*}" "${pair#*=}"
    done
    if options_differ; then
        removed=$(switch_options)
        options=$(new_options | paste -sd, -)
        takes_over_options && reset=true || reset=false
        write_setting kxkbrc Layout Options "$options"
        ! "$reset" || write_setting kxkbrc Layout ResetOldOptions true
        [ -z "$removed" ] || echo "Removed from the KDE keyboard settings: $(paste -sd, - <<<"$removed" | sed 's/,/, /g')"
    fi
    reload_layout
}
# KWin 6.3 does not watch the file, it listens only to this signal.
reload_layout() { dbus-send --session --type=signal /Layouts org.kde.keyboard.reloadConfig 2>/dev/null || true; }

# ------------------------------------------------------------------------------------------- only the left keys, on Wayland
# KDE does not tell the left Ctrl and Shift from the right ones. This option of the keyboard map takes the name from a right key that is
# pressed while the other modifier is held; KWin does not count a key without a name. Alone it keeps its name, and it always works as
# Ctrl or Shift. The X server does not read the folder, so in an X11 session both sides switch.

readonly LEFT_OPTION=punto:second_left
readonly BLOCK_START='// >>> fcitx5-setup: only the left Ctrl and Shift switch the layout'
readonly BLOCK_END='// <<< fcitx5-setup'
LEFT_REFUSED=false      # KWin could not build the map with it
XKB_CREATED=false       # this run made the folder

left_option_wanted() { ! "$LEFT_REFUSED" && [ -z "$(right_key_option)" ]; }

left_symbols() {
    cat <<'EOF'
// Made by fcitx5-setup, see ../rules/evdev
partial modifier_keys
xkb_symbols "second_left" {
  replace key <RTSH> { type[Group1]="PC_CONTROL_LEVEL2", symbols[Group1]=[ Shift_R, VoidSymbol ], actions[Group1]=[ SetMods(modifiers=Shift), SetMods(modifiers=Shift) ] };
  replace key <RCTL> { type[Group1]="TWO_LEVEL", symbols[Group1]=[ Control_R, VoidSymbol ], actions[Group1]=[ SetMods(modifiers=Control), SetMods(modifiers=Control) ] };
};
EOF
}
rules_without_block() {
    [ -e "$XKB/rules/evdev" ] || return 0
    # A block without its last line may be followed by lines of the user, so it stays.
    awk -v start="$BLOCK_START" -v end="$BLOCK_END" '
        $0 == start { printf "%s", block; block = ""; inside = 1; next }
        !inside { print; next }
        $0 == end { block = ""; inside = 0; next }
        { block = block $0 "\n" }
        END { printf "%s", block }' "$XKB/rules/evdev"
}
left_rules() {
    local own
    own=$(rules_without_block)
    printf '%s\n' "${own:-! include %S/evdev}" "$BLOCK_START" '! option = symbols' "  $LEFT_OPTION = +punto(second_left)" "$BLOCK_END"
}
left_files_differ() {
    left_option_wanted || return 1
    ! left_symbols | cmp -s - "$XKB/symbols/punto" || ! left_rules | cmp -s - "$XKB/rules/evdev"
}
write_left_files() {
    local text
    left_files_differ || return 0
    [ -d "$XKB" ] || XKB_CREATED=true
    backup "$XKB/symbols/punto"
    backup "$XKB/rules/evdev"
    mkdir -p "$XKB/symbols" "$XKB/rules"
    left_symbols >"$XKB/symbols/punto"
    text=$(left_rules)
    printf '%s\n' "$text" >"$XKB/rules/evdev"
}
remove_left_files() {
    local own
    own=$(rules_without_block)
    rm -f "$XKB/symbols/punto"
    if [ -z "$own" ] || [ "$own" = '! include %S/evdev' ]; then rm -f "$XKB/rules/evdev"; else printf '%s\n' "$own" >"$XKB/rules/evdev"; fi
    rmdir "$XKB/symbols" "$XKB/rules" "$XKB" 2>/dev/null || true
}

kwin_started() { # the time
    local pid
    pid=$(pgrep -u "$(id -u)" -o -x kwin_wayland) || return 1
    echo $(($(date +%s) - $(ps -o etimes= -p "$pid")))
}
# KWin looks for the folder only when it starts.
folder_is_new() {
    local born started
    born=$(stat -c %W "$XKB" 2>/dev/null) || return 1
    [[ $born =~ ^[1-9][0-9]*$ ]] || { "$XKB_CREATED"; return; }
    started=$(kwin_started) || return 1
    [ "$born" -ge "$started" ]
}
# What this KWin wrote about the keyboard map since the settings were changed. The one before the login did not know the folder.
keyboard_log_says() { # text
    local since started
    since=$(stat -c %Y "$CFG/kxkbrc" 2>/dev/null) && started=$(kwin_started) || return 1
    [ "$since" -ge "$started" ] || since=$((started - 1))      # the age is in whole seconds
    journalctl --user --since "@$since" -o cat 2>/dev/null | grep -F "$1" >/dev/null
}
# A map that cannot be built costs the user all keyboard options, so ours goes away again.
check_left_keys() {
    left_option_wanted && kwin_runs || return 0
    keyboard_log_says 'Could not create xkb keymap from configuration' || return 0
    backup "$CFG/kxkbrc"
    backup "$XKB/rules/evdev"
    LEFT_REFUSED=true
    remove_left_files
    write_setting kxkbrc Layout Options "$(other_options | paste -sd, -)"
    reload_layout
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

# The two that every Plasma has; an entry that is not in the file has its default keys.
readonly NEXT_LAYOUT='Switch to Next Keyboard Layout' LAST_LAYOUT='Switch to Last-Used Keyboard Layout'
switcher_names() { { shortcut_names; printf '%s\n' "$NEXT_LAYOUT" "$LAST_LAYOUT"; } | awk '!seen[$0]++'; }
default_keys() { case $1 in "$NEXT_LAYOUT") echo 'Meta+Alt+K' ;; "$LAST_LAYOUT") echo 'Meta+Alt+L' ;; esac; }

keys_of() { # name: prints its keys; fails when it has none
    local keys
    if [[ "$(setting kglobalshortcutsrc "$SWITCHER" "$1")" =~ $SHORTCUT_ENTRY ]]; then keys=${BASH_REMATCH[1]}; else keys=$(default_keys "$1"); fi
    case $keys in '' | none) return 1 ;; esac
    printf '%s' "$keys"
}
has_no_keys() { ! keys_of "$1" >/dev/null; }

shortcuts_differ() {
    local name names
    mapfile -t names < <(switcher_names)
    for name in "${names[@]}"; do
        has_no_keys "$name" || return 0
    done
    return 1
}

accel() { # method, signature, arguments: a call of the shortcut service
    busctl --user --auto-start=no --timeout=3 --json=short call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel "$@" 2>/dev/null
}

# KWin holds the shortcuts in memory and writes the file, so the shortcut service has to change them.
clear_over_bus() { # name
    accel setForeignShortcutKeys 'asa(ai)' 4 "$SWITCHER" "$1" 'Keyboard Layout Switcher' "$1" 0 >/dev/null && wait_for 3 has_no_keys "$1"
}

clear_in_file() { # name
    local rest
    rest="$(default_keys "$1"),$1"
    [[ ! "$(setting kglobalshortcutsrc "$SWITCHER" "$1")" =~ $SHORTCUT_ENTRY ]] || rest=${BASH_REMATCH[3]}${BASH_REMATCH[5]}
    kwriteconfig6 --file kglobalshortcutsrc --group "$SWITCHER" --key "$1" "none,$rest" || true
}

# The keys as a person writes them. A shortcut of modifiers alone has a "+" at its end.
readable_keys() { sed -E 's/\\,/,/g; s/([A-Za-z])\+(\t|$)/\1\2/g; s/\t/, /g' <<<"$1"; }

clear_shortcuts() {
    local name names keys
    mapfile -t names < <(switcher_names)
    for name in "${names[@]}"; do
        keys=$(keys_of "$name") || continue
        clear_over_bus "$name" || clear_in_file "$name"
        keys=$(readable_keys "$keys")
        if has_no_keys "$name"; then
            echo "Removed the KDE shortcut \"$name\": $keys"
        else
            warn "the KDE shortcut \"$name\" ($keys) was not removed. Clear it in System Settings -> Keyboard."
        fi
    done
}

# ------------------------------------------------------------------------------------------------- the hotkeys as a KDE shortcut

GIVEN=()            # the combinations (0 and 1) that the shortcut gets
TAKEN=()            # sentences about combinations that another action has
KEPT=               # why Fcitx5 keeps its own hotkeys, when it does
REGISTERED=false    # this run gives the keys to KDE
TAKEN_BACK=false    # this run took them back, and Fcitx5 has to get hotkeys of its own

in_plasma() { kwin_runs || pgrep -u "$(id -u)" -x plasmashell >/dev/null; }
service_answers() { accel globalShortcutsByKey '(ai)(i)' 4 "${KEY_CODES[1]}" 0 0 0 0 >/dev/null; }

# Who has a combination, apart from the layout switcher of KDE, as lines "action<TAB>its name<TAB>component<TAB>its name".
key_owners() { # 0 or 1
    local code string='"([^"\\]|\\.)*"'
    if in_plasma; then
        for code in ${KEY_CODES[$1]}; do
            accel globalShortcutsByKey '(ai)(i)' 4 "$code" 0 0 0 0 | grep -oE "\\[$string,$string,$string,$string,$string,$string," |
                sed -E 's/^\["//; s/","/\t/g; s/",$//; s/\\"/"/g' | cut -f 1-4 || true
        done
    elif [ -e "$CFG/kglobalshortcutsrc" ]; then
        # An entry of a program is "keys,default keys,name"; under [services] it holds only the keys.
        awk -v wanted="${KEY_TEXTS[$1]}" '
            /^\[/ { part = substr($0, 2, length($0) - 2); service = sub(/^services\]\[/, "", part); next }
            /^_k_friendly_name=/ || !index($0, "=") { next }
            { action = $0; sub(/=.*/, "", action); value = substr($0, length(action) + 2); name = part; keys = value
              if (!service) { name = value; sub(/^([^\\,]|\\.)*,([^\\,]|\\.)*,?/, "", name); sub(/,.*/, "", keys) }
              count = split(keys, list, /\\t/)
              for (i = 1; i <= count; i++) { key = list[i]; if (key ~ /[A-Za-z]\+$/) sub(/\+$/, "", key)
                  if (key == wanted) printf "%s\t%s\t%s\t%s\n", action, (name == "" ? action : name), part, part } }' "$CFG/kglobalshortcutsrc"
    fi | awk -F '\t' -v OFS='\t' -v switcher="$SWITCHER" '$2 == "" { $2 = $1 } $4 == "" { $4 = $3 } $3 != switcher && !seen[$1 "\t" $3]++'
}
owns_key() { key_owners "$1" | cut -f 3 | grep -qxF "$SHORTCUT"; }      # 0 or 1: is it ours?
foreign_owner() { key_owners "$1" | awk -F '\t' -v own="$SHORTCUT" '$3 != own' | head -n 1; }

service_file() { # component: its desktop file
    local folder
    for folder in "$DATA/kglobalaccel" "$DATA/applications" /usr/share/kglobalaccel /usr/share/applications; do
        [ ! -f "$folder/$1" ] || { printf '%s' "$folder/$1"; return; }
    done
    return 1
}
# A shortcut of the user with the same work, for example a command added in System Settings.
switches_fcitx() { # component
    local file
    case $1 in *.desktop) ;; *) return 1 ;; esac
    file=$(service_file "$1") && grep -qE '^Exec=.*(Controller1[^A-Za-z]+Toggle|fcitx5-remote +-t)' "$file"
}
# The action of a service shortcut has no name of its own in the files of KDE.
service_name() { # component, name when it has no desktop file
    local file name=
    ! file=$(service_file "$1") || name=$(sed -n '/^Name=/{s///p;q}' "$file")
    printf '%s' "${name:-$2}"
}
replace_owner() { # action, its name, component, its name
    if in_plasma; then
        accel setForeignShortcutKeys 'asa(ai)' 4 "$3" "$1" "$4" "$2" 0 >/dev/null || true
    else
        kwriteconfig6 --file kglobalshortcutsrc --group services --group "$3" --key "$1" none || true
    fi
}

# Which combinations are free for us, without a change. One of a shortcut that does the same counts as free.
plan_hotkeys() {
    local i owner action name component program
    GIVEN=() TAKEN=()
    for i in "${!KEY_NAMES[@]}"; do
        owner=$(foreign_owner "$i")
        IFS=$'\t' read -r action name component program <<<"$owner"
        if [ -z "$owner" ] || switches_fcitx "$component"; then
            GIVEN+=("$i")
        else
            case $component in *.desktop) name=$(service_name "$component" "$name") ;; *) name="$name ($program)" ;; esac
            TAKEN+=("${KEY_NAMES[$i]} belongs to another KDE action and stays there: $name.
  To switch the layout with it, remove it from that action in System Settings -> Keyboard -> Shortcuts, then run this script again.")
        fi
    done
    [ "${#GIVEN[@]}" -gt 0 ] && KEPT= || KEPT="both combinations belong to other KDE actions, which may keep them from Fcitx5 there too"
    fcitx_hotkeys
}
# Fcitx5 has hotkeys of its own only when the shortcut has none.
fcitx_hotkeys() {
    TRIGGER_KEYS=() FORWARD_KEYS=()
    [ -n "$KEPT" ] || return 0
    TRIGGER_KEYS=("${KEPT_TRIGGER_KEYS[@]}") FORWARD_KEYS=("${KEPT_FORWARD_KEYS[@]}")
}

given_texts() { # separator
    local i texts=()
    for i in "${GIVEN[@]}"; do texts+=("${KEY_TEXTS[$i]}"); done
    (IFS=$1; printf '%s' "${texts[*]}")
}
# The command never starts Fcitx5, and it always succeeds: otherwise each press without Fcitx5 would leave a failed unit.
shortcut_file() {
    cat <<EOF
[Desktop Entry]
Type=Application
Name=$SHORTCUT_NAME
Exec=sh -c "busctl --user --auto-start=no call org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1 Toggle >/dev/null 2>&1 || :"
NoDisplay=false
StartupNotify=false
X-KDE-Shortcuts=$(given_texts ,)
EOF
}
own_entry() { kreadconfig6 --file kglobalshortcutsrc --group services --group "$SHORTCUT" --key _launch; }
# Without a session: an entry with other keys wins over the file. None is fine, and the order does not matter. "Ctrl+Shift+" counts as other
# keys: Plasma 6.3 and 6.6 cannot read it at the next login.
own_entry_differs() {
    local keys
    keys=$(own_entry | tr '\t' '\n' | sort)
    [ -n "$keys" ] && [ "$keys" != "$(given_texts $'\n' | sort)" ]
}

hotkeys_differ() {
    local i
    if [ "${#GIVEN[@]}" -eq 0 ]; then [ -e "$SHORTCUT_FILE" ]; return; fi
    # KDE puts a line "#!/usr/bin/env xdg-open" before it.
    shortcut_file | cmp -s - <(grep -v '^#' "$SHORTCUT_FILE" 2>/dev/null) || return 0
    if ! in_plasma; then own_entry_differs; return; fi
    for i in "${!KEY_NAMES[@]}"; do
        case " ${GIVEN[*]} " in
            *" $i "*) owns_key "$i" && [ -z "$(foreign_owner "$i")" ] || return 0 ;;
            *) ! owns_key "$i" || return 0 ;;
        esac
    done
    return 1
}

confirmed() { # 0 or 1, last moment: does KDE name our shortcut as the only owner?
    until owns_key "$1" && [ -z "$(foreign_owner "$1")" ]; do
        [ "$SECONDS" -lt "$2" ] || return 1
        sleep 0.25
    done
}
register_shortcut() {
    local i codes=()
    for i in "${GIVEN[@]}"; do codes+=(4 "${KEY_CODES[$i]%% *}" 0 0 0); done
    accel doRegister as 4 "$SHORTCUT" _launch "$SHORTCUT_NAME" "$SHORTCUT_NAME" >/dev/null || true
    # 6: the keys are set now and are not replaced by saved ones
    accel setShortcutKeys 'asa(ai)u' 4 "$SHORTCUT" _launch "$SHORTCUT_NAME" "$SHORTCUT_NAME" "${#GIVEN[@]}" "${codes[@]}" 6 >/dev/null || true
}
write_shortcut_file() {
    mkdir -p "$(dirname "$SHORTCUT_FILE")"
    shortcut_file >"$SHORTCUT_FILE"
}

take_back_hotkeys() {
    TAKEN_BACK=true REGISTERED=false
    if in_plasma; then
        accel setForeignShortcutKeys 'asa(ai)' 4 "$SHORTCUT" _launch "$SHORTCUT_NAME" "$SHORTCUT_NAME" 0 >/dev/null || true
        accel unregister ss "$SHORTCUT" _launch >/dev/null || true
    fi
    rm -f "$SHORTCUT_FILE"
    kwriteconfig6 --file kglobalshortcutsrc --group services --group "$SHORTCUT" --key _launch --delete '' 2>/dev/null || true
}

# Gives the combinations to KDE. Only when KDE confirms at least one, or without a session, Fcitx5 loses its own.
set_hotkeys() {
    local i owner end fields good=()
    plan_hotkeys        # once more: the layout switcher has no keys now
    hotkeys_differ || return 0
    backup "$SHORTCUT_FILE"
    if [ -n "$KEPT" ]; then take_back_hotkeys; return; fi
    if in_plasma && ! service_answers; then
        KEPT="the shortcut service of KDE does not answer"
    else
        REGISTERED=true     # before the first owner loses its keys: an interrupted run then finishes this step
        write_shortcut_file
        for i in "${GIVEN[@]}"; do
            while owner=$(foreign_owner "$i"); [ -n "$owner" ]; do
                IFS=$'\t' read -ra fields <<<"$owner"
                replace_owner "${fields[@]}"
                [ "$(foreign_owner "$i")" != "$owner" ] || break
                echo "Replaced your shortcut \"$(service_name "${fields[2]}" "${fields[1]}")\", which did the same: \"$SHORTCUT_NAME\" switches the layout now, and yours has no keys."
            done
        done
        if in_plasma; then
            register_shortcut
            end=$((SECONDS + 4))
            for i in "${GIVEN[@]}"; do ! confirmed "$i" "$end" || good+=("$i"); done
            [ "${#good[@]}" -gt 0 ] || KEPT="KDE did not accept the shortcut"
            if [ "${#good[@]}" -lt "${#GIVEN[@]}" ] && [ -z "$KEPT" ]; then
                for i in "${GIVEN[@]}"; do
                    case " ${good[*]} " in *" $i "*) ;; *) TAKEN+=("KDE did not accept ${KEY_NAMES[$i]} as a shortcut. Run this script again after a new login.") ;; esac
                done
                GIVEN=("${good[@]}")
                write_shortcut_file
                register_shortcut       # the other one must not stay with us beside its owner
            fi
        elif own_entry_differs; then
            kwriteconfig6 --file kglobalshortcutsrc --group services --group "$SHORTCUT" --key _launch "$(given_texts $'\t')"
        fi
    fi
    if [ -n "$KEPT" ]; then take_back_hotkeys; GIVEN=(); fi
    fcitx_hotkeys
}

# Does the settings file of Fcitx5 give it one of our combinations?
fcitx_has_hotkeys() {
    [ -e "$CFG/fcitx5/config" ] && ini_values "$CFG/fcitx5/config" |
        grep -qiE $'\tHotkey/(TriggerKeys|EnumerateForwardKeys)\t[0-9]+=(Control\\+Shift(_[LR])?|Shift\\+Control(_[LR])?|Super\\+space)$'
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
    # The hotkeys must have one owner. Fcitx5 still has its own when the run ended before its new settings were written.
    if [ "$status" -ne 0 ] && "$REGISTERED"; then
        if fcitx_has_hotkeys; then take_back_hotkeys || true; elif in_plasma; then register_shortcut; fi
    elif [ "$status" -ne 0 ] && "$TAKEN_BACK"; then
        take_back_hotkeys || true       # the signal may have come in the middle of it
        fcitx_hotkeys
        FILES=()
        { collect_files && write_files; } || true
    fi
    if [ "$status" -ne 0 ] && [ -n "${ENTRY:-}" ]; then
        select_entry "$ENTRY" || true
        start_service
        printf '\nError: the script stopped before the end. Fcitx5 is selected as the input method; run the script again.\n' >&2 || true
        ! "$LOAD_PUNTO" || printf 'If the icon of Punto is not in the tray then, start Punto from the application menu.\n' >&2 || true
        tidy_backup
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
# 1 is the first layout, 2 the second. CurrentInputMethod is not enough: without a text field it can stay the same.
state() { fcitx State | sed -n 's/^{"type":"i","data":\[\([12]\)\]}$/\1/p'; }
label() {
  fcitx AvailableInputMethods | grep -o "\[\"$1\",\"[^\"]*\"" | head -n 1 |
    sed 's/^\["[^"]*","//; s/"$//'
}
show() {
  busctl --user --auto-start=no call org.kde.plasmashell /org/kde/osdService \
    org.kde.osdService kbdLayoutChanged s "$1" >/dev/null 2>&1
}

last="$(state)"
# The Fcitx5 tray icon emits NewIcon on a layout switch in a text field; the hotkeys call Toggle.
dbus-monitor --session \
  "type='signal',interface='org.kde.StatusNotifierItem',member='NewIcon'" \
  "type='method_call',interface='org.fcitx.Fcitx.Controller1',member='Toggle'" 2>/dev/null |
while read -r line; do
  case "$line" in *member=NewIcon*|*member=Toggle*) ;; *) continue ;; esac
  now="$(state)"
  [ -n "$now" ] || continue                     # Fcitx5 does not run
  if [ -z "$last" ]; then last="$now"; continue; fi
  [ "$now" != "$last" ] || continue             # icon changed, layout did not
  last="$now"
  im=keyboard-us
  [ "$now" = 1 ] || im=keyboard-ru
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
    ! is_fcitx_entry "$(selected_entry)" || layout_differs || left_files_differ || shortcuts_differ || hotkeys_differ || service_differs || extra_differs &&
        return 0
#}kde
    for i in "${!FILES[@]}"; do
        ! file_differs "$i" || return 0
    done
    return 1
}

#{kde
# Whether the right Ctrl and Shift switch too: a sentence when they do.
right_keys_message() {
    local option
    case " ${GIVEN[*]} " in *" 0 "*) ;; *) return 0 ;; esac
    option=$(right_key_option)
    if in_plasma && ! kwin_runs; then
        echo "In an X11 session the right Ctrl and Shift switch the layout too."
    elif [ -n "$option" ]; then
        echo "The right Ctrl and Shift switch the layout too: your keyboard option $option gives one of them another function, so it stays as it is."
    elif "$LEFT_REFUSED"; then
        echo "The right Ctrl and Shift switch the layout too: KWin could not use the keyboard option for the left keys, so it was removed again."
    elif ! kwin_runs; then
        :
    elif folder_is_new; then
        echo "Until the next login the right Ctrl and Shift switch the layout too; after it only the left ones."
    elif keyboard_log_says "$LEFT_OPTION"; then
        echo "The right Ctrl and Shift switch the layout too: KWin ignores the keyboard option for the left keys."
    fi
}

hyprland_message() {
    [ -e "$CFG/systemd/user/hyprland-session.target.d/fcitx5-setup.conf" ] || [ -e "$CFG/systemd/user/fcitx5-setup-hyprland.path" ] || return 0
    echo "You also ran the setup script for Hyprland: both write the same hotkeys of Fcitx5, and the last run wins. For Hyprland run that one again."
}

final_message() {
    local i names=()
    echo
    for i in "${GIVEN[@]}"; do names+=("${KEY_NAMES[$i]}"); done
    if fcitx_runs_under_kwin || { fcitx_runs && ! kwin_runs; }; then
        echo "$1 Fcitx5 is running."
        if [ "${#TAKEN[@]}" -eq "${#KEY_NAMES[@]}" ]; then
            :
        elif [ -n "$KEPT" ]; then
            echo "Press ${KEY_NAMES[0]} or ${KEY_NAMES[1]} in a text field, for example in Kate, to switch the layout."
        else
            echo "Press ${names[0]}${names[1]:+ or ${names[1]}} to switch the layout. The keys work everywhere in the Plasma session, also on the desktop."
        fi
        echo "The flag in the tray changes, and the layout name appears in the screen centre."
        echo "Programs that were already open may need a restart."
    else
        echo "$1 Now log out and log in again: Fcitx5 starts with the Plasma session."
    fi
    if [ -n "$KEPT" ]; then
        warn "the hotkeys work in text fields only, as hotkeys of Fcitx5: $KEPT."
    fi
    for i in "${!TAKEN[@]}"; do echo "${TAKEN[$i]}"; done
    right_keys_message
    hyprland_message
    tidy_backup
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
    SHORTCUT_FILE=$DATA/kglobalaccel/$SHORTCUT
    XKB=$CFG/xkb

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
    plan_hotkeys
    collect_files
    ! punto_unknown || LOAD_PUNTO=true
    if ! anything_differs; then
        if "$LOAD_PUNTO" && kwin_runs; then
            step "Starting Fcitx5 again to load Punto"
            reload_fcitx
            start_punto
        fi
        check_left_keys
        if "$LEFT_REFUSED"; then final_message "Done."; else final_message "Everything is set up already, no setting was changed."; fi
        return
    fi

    step "Stopping Fcitx5"
    stop_fcitx

    step "Writing the settings"
    backup "$CFG/kglobalshortcutsrc"    # once, here: several steps change it, and the first one may create it
    clear_shortcuts     # before the layouts: KWin forgets the shortcut of a layout together with the layout
    write_left_files    # before the option that needs them
    write_layout
    set_hotkeys         # the settings of Fcitx5 follow at once, so that the keys never have two owners
    FILES=()
    collect_files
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
    check_left_keys
    final_message "Done."
}
#}kde
