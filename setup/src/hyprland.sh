# What it does:
#   - installs Fcitx5, its Qt and GTK support and its settings window (asks for sudo, only for this step);
#   - makes one Fcitx5 group with keyboard-us (first) and keyboard-ru, and one layout for all windows;
#   - sets the hotkeys Left Ctrl+Left Shift (in either order) and Super+Space, and clears the other hotkeys that switch;
#   - makes Fcitx5 and, when it is installed, the tray program of Punto start at every login to Hyprland, also in the session managed
#     by uwsm, and starts them at once;
#   - shows US/RU flags in the tray of a bar such as Waybar.
# It never changes your Hyprland configuration. When a keyboard setting or a key binding there, or the variable GTK_IM_MODULE, keeps
# Punto from working, it prints what to change: make the change, then run the script again to check it.
#
# Run it as your normal user in a terminal of the Hyprland session (not as root, not with sudo):
#   bash fcitx5-setup-<your distribution>-hyprland.sh
#
# To go back, remove the start files that this script made (the line with grep leaves files of your own alone), and log in again:
#{target
#   rm ~/.config/systemd/user/hyprland-session.target.d/fcitx5-setup.conf
#}target
#{path
#   systemctl --user stop fcitx5-setup-hyprland.path
#   rm ~/.config/systemd/user/default.target.wants/fcitx5-setup-hyprland.path
#   rm ~/.config/systemd/user/fcitx5-setup-hyprland.path ~/.config/systemd/user/fcitx5-setup-hyprland.service
#}path
#   grep -ls "Made by fcitx5-setup" ~/.config/autostart/{punto,org.fcitx.Fcitx5}.desktop | xargs -r rm
#   systemctl --user daemon-reload
# The files that it changed are in the backup folder that it named; copy them back from there while Fcitx5 does not run.

# systemd makes these units from the autostart files of Fcitx5 and Punto. The session of uwsm starts them by itself; in the plain
#{target
# session, which runs no autostart files, the target of Hyprland asks for them. So there is one process of each in both.
readonly TARGET=hyprland-session.target
#}target
#{path
# session, which runs no autostart files, a path unit does it: it watches the folder in which every Hyprland makes one of its own when it
# starts. This Hyprland has no systemd target that could ask for them. So there is one process of each in both sessions.
readonly WATCH=fcitx5-setup-hyprland
#}path
readonly FCITX_UNIT=app-org.fcitx.Fcitx5@autostart.service
readonly PUNTO_UNIT=app-punto@autostart.service

SESSION=false       # the script runs in a Hyprland session
INSTALLED=false     # the packages are there: from now on Fcitx5 runs again at the end
NEW_START=false     # the start at login was not set up before
PUNTO_HIDDEN=false  # the user turned the start of Punto off

# ---------------------------------------------------------------------------------------------- parts of the distributions
# src/<distro>-hyprland.sh sets PACKAGES, SCRIPT (its file name) and HYPRLAND_FROM (where Hyprland comes from), and defines check_system,
# which calls check_hyprland; it may replace the functions below.
#{target
# It also sets UPDATE, the command that updates the system.
#}target

system_starts_fcitx() { [ -e /etc/xdg/autostart/org.fcitx.Fcitx5.desktop ]; }  # without an autostart file of the user
starts_nothing() { false; }         # autostart file of the user: does it start no Fcitx5 on this system?
own_differs() { false; }            # is something of own_setup missing?
own_setup() { :; }
find_own_steps() { :; }             # more missing steps
explains_variable() { false; }      # GTK_IM_MODULE is set in the session, but in no file that is known: is it in a step of the distribution?

check_hyprland() {
    command -v Hyprland >/dev/null || command -v hyprland >/dev/null || die "Hyprland is not installed. $HYPRLAND_FROM"
#{target
    local folder
    for folder in /usr/lib /usr/local/lib /etc; do
        [ ! -e "$folder/systemd/user/$TARGET" ] || return 0
    done
    die "this Hyprland is too old, it has no $TARGET. Update the system with \"$UPDATE\", then start this script again."
#}target
}

in_hyprland() { [ -n "${HYPRLAND_INSTANCE_SIGNATURE:-}" ] && hyprctl version >/dev/null 2>&1; }

# ------------------------------------------------------------------------------------------------------- the start at login

desktop_value() { # file, key
    awk -v key="$2" '/^\[/ { inside = /^\[Desktop Entry\]/; next }
        inside && match($0, "^" key "[ \t]*=") { value = substr($0, RLENGTH + 1) }
        END { gsub(/^[ \t]+|[ \t\r]+$/, "", value); print value }' "$1"
}

# An empty file, for example a link to /dev/null, counts as hidden too.
is_hidden() { [ ! -s "$1" ] || [ "$(desktop_value "$1" Hidden)" = true ]; }

names_hyprland() { case ";$1;" in *";Hyprland;"*) true ;; *) false ;; esac; }
starts_in_hyprland() { # file; the rule of systemd
    local only
    only=$(desktop_value "$1" OnlyShowIn)
    names_hyprland "$only" || { [ -z "$only" ] && ! names_hyprland "$(desktop_value "$1" NotShowIn)"; }
}

with_hyprland() { # file: its content, changed only so that it starts in Hyprland too
    awk '/^\[/ { inside = /^\[Desktop Entry\]/ }
        inside && match($0, /^(OnlyShowIn|NotShowIn)[ \t]*=[ \t]*/) {
            start = substr($0, 1, RLENGTH); value = substr($0, RLENGTH + 1); sub(/[ \t\r]+$/, "", value)
            if (start ~ /^Only/) { if (value != "") { sub(/;*$/, ";", value); value = value "Hyprland;" } }
            else { value = ";" value ";"; while (sub(/;Hyprland;/, ";", value)); sub(/^;/, "", value); sub(/;+$/, ";", value) }
            $0 = start value
        }
        { print }' "$1"
}

#{target
collect_start_units() {
    START_FILE=$CFG/systemd/user/$TARGET.d/fcitx5-setup.conf
    wanted_file "$START_FILE" <<EOF
# Made by $SCRIPT: starts Fcitx5 and the tray program of Punto with Hyprland.
[Unit]
Wants=$FCITX_UNIT $PUNTO_UNIT
EOF
}
start_differs() { false; }      # nothing but the file
enable_start() { :; }
start_works() { :; }
#}target
#{path
# The service waits until the user manager knows the variables of a Hyprland that runs. The lock file of a session holds the number of its
# process, so what an ended session left behind does not count. It acts once for each session: a Punto that the user ended later stays
# off. A program of the previous session that is still ending is started again. In the session of uwsm the variables may never come;
# there uwsm starts the units. The manager reads its units again first: it may have started before Punto was installed.
collect_start_units() {
    START_FILE=$CFG/systemd/user/$WATCH.path
    START_LINK=$CFG/systemd/user/default.target.wants/$WATCH.path
    wanted_file "$START_FILE" <<EOF
# Made by $SCRIPT: notices the start of Hyprland, which makes a folder there.
[Unit]
Description=Notices the start of Hyprland

[Path]
PathChanged=%t/hypr

[Install]
WantedBy=default.target
EOF
    wanted_file "$CFG/systemd/user/$WATCH.service" < <(
        echo "# Made by $SCRIPT: starts Fcitx5 and the tray program of Punto with Hyprland, once in each session."
        cat <<'EOF'
[Unit]
Description=Starts Fcitx5 and Punto in Hyprland
StartLimitIntervalSec=0

[Service]
Type=oneshot
ExecStart=/bin/sh -c '\
    seen="$$XDG_RUNTIME_DIR/fcitx5-setup-hyprland"; \
    began() { sed "s/.*) //" "/proc/$$1/stat" 2>/dev/null | cut -d " " -f 20; }; \
    end=$$(($$(date +%%s) + 15)); \
    while [ "$$(date +%%s)" -lt "$$end" ]; do \
        running=$$(pgrep -u "$$(id -u)" -x "[Hh]yprland") || exit 0; \
        name=$$(systemctl --user show-environment | sed -n "s/^HYPRLAND_INSTANCE_SIGNATURE=//p"); \
        pid=$$(head -n 1 "$$XDG_RUNTIME_DIR/hypr/$$name/hyprland.lock" 2>/dev/null); \
        if [ -n "$$name" ] && [ -n "$$pid" ] && echo "$$running" | grep -qx "$$pid"; then \
            [ "$$(cat "$$seen" 2>/dev/null)" != "$$name" ] || exit 0; \
            echo "$$name" >"$$seen"; \
            systemctl --user daemon-reload; \
            for unit in app-org.fcitx.Fcitx5@autostart.service app-punto@autostart.service; do \
                main=$$(began "$$(systemctl --user show -P MainPID "$$unit")"); \
                action=start; [ -z "$$main" ] || [ "$$main" -ge "$$(began "$$pid")" ] || action=restart; \
                systemctl --user --no-block $$action "$$unit"; \
            done; \
            exit 0; \
        fi; \
        sleep 0.2; \
    done'
EOF
    )
}
start_differs() { ! [ "$START_LINK" -ef "$START_FILE" ]; }

# The link is what "systemctl --user enable" makes; made by hand it also works without a user service manager.
enable_start() {
    start_differs || return 0
    mkdir -p "$(dirname "$START_LINK")"
    ln -sfn "../$WATCH.path" "$START_LINK"
}

# From now on the unit notices a new session. For this one the script starts the programs itself.
watch() { # start or restart
    local name
    if "$SESSION"; then
        name=$(systemctl --user show-environment 2>/dev/null | sed -n 's/^HYPRLAND_INSTANCE_SIGNATURE=//p' || true)
        echo "${name:-$HYPRLAND_INSTANCE_SIGNATURE}" >"${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/$WATCH" || true
    fi
    systemctl --user daemon-reload 2>/dev/null || true
    systemctl --user "$1" "$WATCH.path" 2>/dev/null || true
}
start_works() { systemctl --user -q is-active "$WATCH.path" 2>/dev/null; }
#}path

collect_start_files() {
    local file=$AUTOSTART/org.fcitx.Fcitx5.desktop ours=false
    collect_start_units

    if [ ! -e "$file" ]; then system_starts_fcitx || ours=true
    elif is_hidden "$file" || starts_nothing "$file"; then ours=true; fi
    if "$ours"; then
        wanted_file "$file" <<EOF
# Made by $SCRIPT
[Desktop Entry]
Type=Application
Name=Fcitx 5
Exec=/usr/bin/fcitx5
Icon=fcitx
NoDisplay=true
OnlyShowIn=Hyprland;
EOF
    elif [ -e "$file" ] && ! starts_in_hyprland "$file"; then
        wanted_file "$file" < <(with_hyprland "$file")
    fi

    # The file of the package starts Punto in KDE only. Without Punto TryExec keeps systemd from making a unit that fails.
    file=$AUTOSTART/punto.desktop
    if [ ! -e "$file" ]; then
        wanted_file "$file" <<EOF
# Made by $SCRIPT
[Desktop Entry]
Type=Application
Name=Punto
Exec=punto
TryExec=punto
Icon=punto
OnlyShowIn=KDE;Hyprland;
EOF
    elif is_hidden "$file"; then
        PUNTO_HIDDEN=true
    elif ! starts_in_hyprland "$file"; then
        wanted_file "$file" < <(with_hyprland "$file")
    fi
}

write_all() {
    local file=$AUTOSTART/org.fcitx.Fcitx5.desktop
    if [ -L "$file" ] && [ -e "$file" ] && [ ! -f "$file" ]; then   # a link to /dev/null
        backup "$file"
        rm "$file"
    fi
    for file in "${FILES[@]}"; do      # a link into a folder that does not exist yet
        [ ! -L "$file" ] || mkdir -p "$(dirname "$(readlink -m "$file")")"
    done
    write_files
    enable_start
    own_setup
}

# ------------------------------------------------------------------------------------------------------- stop and start

# Fcitx5 writes its profile when it ends, so it must not run while its files change.
stop_fcitx() {
    systemctl --user stop "$FCITX_UNIT" 2>/dev/null || true
    kill_fcitx
}
kill_fcitx() { # one that the user's configuration or a program started
    fcitx_runs || return 0
    pkill -u "$(id -u)" -x fcitx5 || true
    wait_for 5 fcitx_stopped || die "Fcitx5 does not stop. Log out, log in and start this script again."
}
start_fcitx() {
    systemctl --user daemon-reload 2>/dev/null || true
    systemctl --user start "$FCITX_UNIT" 2>/dev/null || true
    if wait_for 10 fcitx_runs && [ -e "$PUNTO_ADDON" ]; then
        wait_for 5 punto_known || true      # the process runs some time before it answers
    fi
}

tray_program_runs() { pgrep -u "$(id -u)" -x punto >/dev/null; }

# Punto turned off: its tray program writes this when the user ends it, and an addon can be disabled in Fcitx5.
punto_off() {
    [ "$(punto_state)" != true ] || grep -qsx 'Enabled=False' "$CFG/fcitx5/conf/punto.conf"
}

# The tray program turns Punto on when it starts, so it starts only when that cannot be against the user's wish. One that runs is
# left alone: it finds the new Fcitx5 by itself.
start_punto() {
    "$NEW_START" || "$LOAD_PUNTO" || return 0
    ! "$PUNTO_HIDDEN" && command -v punto >/dev/null && ! tray_program_runs && ! punto_off || return 0
    systemctl --user start "$PUNTO_UNIT" 2>/dev/null || true
    wait_for 3 tray_program_runs || warn "the tray program did not start. Start Punto from the application menu."
}

# However the script ends after the installation, Fcitx5 runs again in the session.
finish() {
    local status=$?
    trap - EXIT
    trap '' HUP INT TERM PIPE       # a second Ctrl+C must not stop this part
    if [ "$status" -ne 0 ] && "$INSTALLED"; then
        if "$SESSION" && ! fcitx_runs; then
            start_fcitx || true
            fcitx_runs || systemd-run --user --quiet --collect fcitx5 2>/dev/null || true
        fi
        # The next run would find everything in place and not start it.
        if "$SESSION" && [ -e "$START_FILE" ]; then start_punto || true; fi
        printf '\nError: the script stopped before the end; run the script again.\n' >&2 || true
        [ ! -d "$BACKUP" ] || printf 'Previous files are saved in: %s\n' "$BACKUP" >&2 || true
    fi
    rm -rf "$STAGE"
    exit "$status"
}

# ------------------------------------------------------------------------------------------- what the user has to change

STEPS=()    # each keeps Fcitx5 or Punto from working
HINTS=()    # these do not

# The file that this version of Hyprland reads: hyprland.conf up to 0.54, hyprland.lua from 0.57 on, in between hyprland.lua if there is one.
config_format() {
    local text major=0 minor=0
    if "$SESSION"; then text=$(hyprctl version 2>/dev/null || true)
    else text=$(XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$(id -u)} Hyprland --version 2>/dev/null || true); fi
    read -r major minor < <(sed -nE 's/^Hyprland v?([0-9]+)\.([0-9]+).*/\1 \2/p' <<<"$text") || true
    case $((${major:-0} * 1000 + ${minor:-0})) in
        [1-9] | [1-4][0-9] | 5[0-4]) echo conf ;;
        0 | 55 | 56) if [ -e "$HYPR/hyprland.lua" ] || [ ! -e "$HYPR/hyprland.conf" ]; then echo lua; else echo conf; fi ;;   # 0: not known
        *) echo lua ;;
    esac
}

# The lines of hyprland.conf and of the files that it includes as "file:line<TAB>key<TAB>value"; the key has its sections in front, such as
# input:kb_layout. A "#" begins a comment, "##" is a plain "#". Values that use a variable stay as they are written.
conf_code() { # file
    local file=$1 lines place key value path
    path=$(readlink -f "$file") || return 0
    [ -f "$file" ] && [ -r "$file" ] && [[ $CONF_READ != *"|$path|"* ]] || return 0
    CONF_READ+="|$path|"
    lines=$(awk '{
            gsub(/##/, "\001"); sub(/#.*/, ""); gsub(/\001/, "#"); gsub(/^[ \t]+|[ \t\r]+$/, "")
            if ($0 ~ /^}/) { sub(/[^:]*:$/, "", section); next }
            if ($0 ~ /\{$/ && $0 !~ /=/) { sub(/[ \t]*\{$/, ""); gsub(/:/, "."); section = section $0 ":"; next }
            if (!(at = index($0, "="))) next
            key = substr($0, 1, at - 1); value = substr($0, at + 1); sub(/[ \t]+$/, "", key); sub(/^[ \t]+/, "", value)
            print FILENAME ":" FNR "\t" section key "\t" value
        }' "$file")
    while IFS=$'\t' read -r place key value; do
        [ -n "$place" ] || continue
        printf '%s\t%s\t%s\n' "$place" "$key" "$value"
        [ "$key" = source ] || continue
        case $value in "~/"*) value=$HOME/${value#"~/"} ;; '$HOME/'*) value=$HOME/${value#'$HOME/'} ;; esac
        case $value in /*) ;; *) value=$(dirname "$file")/${value#./} ;; esac
        while IFS= read -r path; do conf_code "$path"; done < <(compgen -G "$value" || true)
    done <<<"$lines"
}
conf_settings() { # key: "file:line<TAB>value" for each line that sets it
    awk -F '\t' -v key="$1" '$2 ~ ("^(input|device[^:]*):(.*:)?" key "$") { print $1 "\t" $3 }' <<<"$CODE"
}

# The lines of files as "file:line<TAB>code"; comments of Lua are left out.
lua_code() {
    local files=()
    mapfile -d '' files < <(find -L "$HYPR" -name '*.lua' -type f -readable -print0 2>/dev/null | sort -z)
    [ "${#files[@]}" -gt 0 ] || return 0
    awk 'FNR == 1 { block = "" }
        {
            line = $0; code = ""
            while (line != "") {
                if (block != "") {
                    if (!(at = index(line, block))) break
                    line = substr(line, at + length(block)); block = ""
                } else if (match(line, /^("([^"\\]|\\.)*"|\x27([^\x27\\]|\\.)*\x27|[^"\x27-]+)/)) {
                    code = code substr(line, 1, RLENGTH); line = substr(line, RLENGTH + 1)
                } else if (match(line, /^--\[=*\[/)) {
                    block = substr(line, 3, RLENGTH - 2); gsub(/\[/, "]", block); line = substr(line, RLENGTH + 1)
                } else if (line ~ /^--/) break
                else { code = code substr(line, 1, 1); line = substr(line, 2) }
            }
            if (code ~ /[^ \t]/) print FILENAME ":" FNR "\t" code
        }' "${files[@]}"
}

lua_settings() { # key: "file:line<TAB>value" for each line that sets it to a plain text
    awk -F '\t' -v key="$1" '{
            place = $1; code = substr($0, length($1) + 2)
            while (match(code, "(^|[^A-Za-z0-9_])" key "[\"\x27\\]]*[ \t]*=[ \t]*")) {
                code = substr(code, RSTART + RLENGTH)
                if (match(code, /^("[^"]*"|\x27[^\x27]*\x27)/)) print place "\t" substr(code, 2, RLENGTH - 2)
            }
        }' <<<"$CODE"
}

# What the rest needs of the configuration, in the format that is used: CODE has its lines.
settings() { "${FORMAT}_settings" "$1"; }
assignment() { # key, value
    if [ "$FORMAT" = lua ]; then printf '%s = "%s"' "$1" "$2"; else printf '%s =%s' "$1" "${2:+ $2}"; fi
}

# A list such as "us, ru" without spaces and without empty ends.
tidy() { tr -d '[:space:]' <<<"$1"; }
first_item() { local list; list=$(tidy "$1"); printf '%s' "${list%%,*}"; }
has_switch_option() { case ",$(tidy "$1")" in *,grp:*) true ;; *) false ;; esac; }
other_options() { tidy "$1" | tr ',' '\n' | sed '/^grp:/d; /^$/d' | paste -sd, -; }

# Fcitx5 gets the keys through the layout of Hyprland, which must be plain US, and a grp: option takes the hotkey from it.
new_values() { # layout, variant, options: "key<TAB>new value" for each one that has to change
    local layout
    layout=$(first_item "$1")
    if [ -n "$layout" ] && [ "$layout" != us ]; then
        printf 'kb_layout\tus\n'
        [ -z "$(tidy "$2" | tr -d ',')" ] || printf 'kb_variant\t\n'
    elif [ -n "$(first_item "$2")" ]; then
        printf 'kb_variant\t\n'
    fi
    ! has_switch_option "$3" || printf 'kb_options\t%s\n' "$(other_options "$3")"
}

edit_line() { # key, new value, old value, its place
    printf '\n        %s\n            now "%s"%s' "$(assignment "$1" "$2")" "$3" "$4"
}

places() { # key, value, command that shows it: the lines that hold it
    local found
    found=$(settings "$1" | while IFS=$'\t' read -r place value; do
        [ "$(tidy "$value")" != "$(tidy "$2")" ] || printf '%s\n' "$place"
    done | paste -sd' ' | sed 's/ \//, \//g')
    if [ -n "$found" ]; then
        printf ' in %s' "$found"
    else
        printf '. No line in %s\n            sets this value directly; to see it: %s' "$FILES_NAME" "$3"
    fi
}

readonly KEYBOARD_WHY=$'With these values Hyprland switches the layout itself,\n     keeps the hotkey from Fcitx5 or changes the letters. Set:'
readonly KEYBOARD_END=$'\n     Hyprland reads the file when you save it, no new login is needed.'

option_value() { # name: the value of the running Hyprland; with hyprland.conf an empty one is shown as [[EMPTY]]
    hyprctl getoption "input:$1" 2>/dev/null | sed -n 's/^str: //p' | sed 's/^\[\[EMPTY\]\]$//' || true
}

# The keyboards of the running Hyprland as "name|layout|variant|options", without those that programs such as Fcitx5 make.
keyboards() {
    hyprctl devices 2>/dev/null | awk '/^[^ \t]/ { on = /^Keyboards:/ }
        on && /^\tKeyboard at/ { getline; sub(/^[ \t]+/, ""); name = $0 }
        on && match($0, /l "[^"]*", v "[^"]*", o "[^"]*"/) && name !~ /^hl-virtual-keyboard/ {
            split(substr($0, RSTART, RLENGTH), part, "\""); print name "|" part[2] "|" part[4] "|" part[6] }' || true
}

find_keyboard_steps() {
    local key value text name layout variant options
    local -A global=() own=()
    for key in kb_layout kb_variant kb_options; do global[$key]=$(option_value "$key"); done
    text=$(new_values "${global[kb_layout]}" "${global[kb_variant]}" "${global[kb_options]}" | while IFS=$'\t' read -r key value; do
        edit_line "$key" "$value" "${global[$key]}" "$(places "$key" "${global[$key]}" "hyprctl getoption input:$key")"
    done)
    [ -z "$text" ] || STEPS+=("The keyboard settings of Hyprland. $KEYBOARD_WHY$text$KEYBOARD_END")

    while IFS='|' read -r name layout variant options; do
        own=([kb_layout]=$layout [kb_variant]=$variant [kb_options]=$options)
        text=$(new_values "$layout" "$variant" "$options" | while IFS=$'\t' read -r key value; do
            [ "$(tidy "${own[$key]}")" != "$(tidy "${global[$key]}")" ] || continue
            edit_line "$key" "$value" "${own[$key]}" "$(places "$key" "${own[$key]}" "hyprctl devices")"
        done)
        [ -z "$text" ] || STEPS+=("The settings of the keyboard \"$name\" in Hyprland. $KEYBOARD_WHY$text$KEYBOARD_END")
    done < <(keyboards)
}

# Without a running Hyprland every line of the files counts, because nothing says which of them is in use.
find_keyboard_steps_in_files() {
    local key place value new text= layout=      # the last layout that has to change
    for key in kb_layout kb_variant kb_options; do
        while IFS=$'\t' read -r place value; do
            [ -n "$place" ] || continue
            case $key in
                kb_layout) new=$(new_values "$value" '' ''); [ -z "$new" ] || layout=$value ;;
                kb_variant) new=$(new_values "$layout" "$value" '' | sed '/^kb_layout/d') ;;
                kb_options) new=$(new_values '' '' "$value") ;;
            esac
            [ -z "$new" ] || text+=$(edit_line "$key" "${new#*$'\t'}" "$value" " in $place")
        done < <(settings "$key")
    done
    [ -z "$text" ] || STEPS+=("The keyboard settings of Hyprland. $KEYBOARD_WHY$text$KEYBOARD_END")
}

harmful_value() { case $1 in '' | wayland) false ;; *) true ;; esac; }

# The lines "file:line<TAB>value" that set GTK_IM_MODULE at login.
variable_lines() {
    local files=() file
    for file in "$CFG"/environment.d/*.conf "$CFG/uwsm/env" "$CFG/uwsm/env-hyprland" "$HOME/.profile" "$HOME/.bash_profile" \
        "$HOME/.zprofile" /etc/environment; do
        [ ! -f "$file" ] || [ ! -r "$file" ] || files+=("$file")
    done
    if [ "$FORMAT" = conf ]; then
        awk -F '\t' '$2 ~ /^envd?$/ && $3 ~ /^GTK_IM_MODULE[ \t]*,/ { sub(/^[^,]*,[ \t]*/, "", $3); print $1 "\t" $3 }' <<<"$CODE"
    else sed -nE 's/^([^\t]*)\t.*["'\'']GTK_IM_MODULE["'\''][ \t]*,[ \t]*["'\'']([^"'\'']*)["'\''].*/\1\t\2/p' <<<"$CODE"; fi
    [ "${#files[@]}" -eq 0 ] || awk '{
            sub(/(^|[ \t])#.*/, ""); found = 0
            while (match($0, /(^|[ \t;&])GTK_IM_MODULE=/)) {   # the last one in a line counts
                found = 1; $0 = substr($0, RSTART + RLENGTH)
                match($0, /^("[^"]*"|\x27[^\x27]*\x27|[^ \t;&]*)/); value = substr($0, 1, RLENGTH); $0 = substr($0, RLENGTH + 1)
            }
            gsub(/["\x27]/, "", value)
            if (found) print FILENAME ":" FNR "\t" value
        }' "${files[@]}"
}

find_variable_step() {
    local place value current='' found=''
    while IFS=$'\t' read -r place value; do
        ! harmful_value "$value" || found+=$'\n        '"in $place, now \"$value\""
    done < <(variable_lines)
    if "$SESSION"; then
        current=$(systemctl --user show-environment 2>/dev/null | sed -n 's/^GTK_IM_MODULE=//p' || true)
        harmful_value "$current" || current=${GTK_IM_MODULE:-}
    fi
    if [ -z "$found" ]; then
        harmful_value "$current" || return 0
        ! explains_variable || return 0
        found=$'\n        '"This session has the value \"$current\". None of the files that the script knows sets it. If you have removed it
        already, only the new login is left; otherwise look for it in the other start files of your shell and session."
    fi
    STEPS+=("The variable GTK_IM_MODULE. With it Punto does not work in Firefox and other GTK programs. Remove it, then log out and
     log in again. The value \"wayland\" or no value is fine.$found")
}

# ---------------------------------------------------------------------------------------------------------------- key bindings

# The bindings of the running Hyprland as "modifier mask|key|key code". Left out are those of a submap and those that let the key through.
bindings() {
    hyprctl binds 2>/dev/null | awk '
        function value() { sub(/^[^:]*: ?/, ""); return $0 }
        /^bind/ { through = /^bind[a-z]*n/ }       # up to 0.56 the flags are letters here
        /^\tflags:/ { through = /non_consuming/ } /^\tmodmask:/ { mask = value() } /^\tsubmap:/ { submap = value() }
        /^\tkey:/ { key = value() }
        /^\tkeycode:/ { if (!through && submap == "") print mask "|" tolower(key) "|" value() }' || true
}

# The keys of an action of Punto, one in a line: those in its settings, otherwise the defaults.
action_keys() { # option, default keys
    local file=$CFG/fcitx5/conf/punto.conf lines=
    [ ! -f "$file" ] || lines=$(ini_lines "$file")
    if grep -qE $'^list\t/?'"$1\$" <<<"$lines"; then
        sed -nE $'s/^value\t'"$1"$'\t[0-9]+=//p' <<<"$lines"
    else
        printf '%s\n' "${@:2}"
    fi
}

is_bound() { # key as Fcitx5 writes it, such as Control+Shift+Pause; BINDINGS has the bindings
    local key=${1##*+} mask=0 code=none part
    for part in $(tr '+' ' ' <<<"${1%"$key"}"); do
        case $part in Shift) mask=$((mask | 1)) ;; Control) mask=$((mask | 4)) ;; Alt) mask=$((mask | 8)) ;; Super) mask=$((mask | 64)) ;; esac
    done
    key=${key,,}
    case $key in pause | break) code=127 ;; space) code=65 ;; esac
    awk -F '|' -v mask="$mask" -v key="$key" -v code="$code" '$1 == mask && ($2 == key || $3 == code) { found = 1 } END { exit !found }' <<<"$BINDINGS"
}

key_name() { sed 's/Control/Ctrl/; s/space/Space/' <<<"$1"; }

find_binding_steps() {
    local key keys taken=() free=0 action option name defaults lines
    BINDINGS=$(bindings)

    while IFS= read -r key; do
        [ -n "$key" ] || continue
        if is_bound "$key"; then taken+=("$(key_name "$key")"); else free=$((free + 1)); fi
    done < <(action_keys ConvertKeys Pause)
    if [ "${#taken[@]}" -gt 0 ]; then
        keys=$(printf ', %s' "${taken[@]}")
        if [ "$free" -eq 0 ]; then
            STEPS+=("The key binding on ${keys#, } in Hyprland. It takes the key from Punto, which then cannot convert the last word. Remove
     the binding, or choose another key in the settings of Punto. \"hyprctl binds\" lists the bindings.")
        else
            HINTS+=("Hyprland has a key binding on ${keys#, }: Punto converts the last word only with its other key.")
        fi
    fi

    while IFS='|' read -r option name defaults; do
        read -ra keys <<<"$defaults"
        while IFS= read -r key; do
            if [ -n "$key" ] && is_bound "$key"; then
                HINTS+=("Hyprland has a key binding on $(key_name "$key"): Punto does not get this key ($name).")
                break
            fi
        done < <(action_keys "$option" "${keys[@]}")
    done <<'EOF'
ConvertSelectionKeys|convert the selection|Shift+Pause
InvertCaseKeys|change the case|Alt+Pause
TransliterateKeys|transliterate|Control+Pause Control+Break
NumberToWordsKeys|number to words|Control+Shift+Pause Control+Shift+Break
EOF

    if is_bound Super+space; then
        HOTKEYS="Left Ctrl+Shift"
        HINTS+=("Hyprland has a key binding on Super+Space: it does not switch the layout, Left Ctrl+Shift does.")
    fi

    [[ "$(option_value kb_layout)$(keyboards | cut -d'|' -f2)" == *,* ]] || return 0
    if [ "$FORMAT" = conf ]; then
        hyprctl binds 2>/dev/null | grep '^[[:space:]]arg:.*switchxkblayout' >/dev/null || return 0
        lines=$(awk -F '\t' '$2 ~ /^bind[a-z]*$/ && $3 ~ /switchxkblayout/ { print "        in " $1 }' <<<"$CODE")
        [ -n "$lines" ] || lines="        \"hyprctl binds\" shows it"
    else    # hyprctl does not show the command of a binding of Lua, the configuration files do
        lines=$(awk -F '\t' '
        /bind[a-z]*[ \t]*\(/ && depth <= 0 { place = $1; depth = 0; open = 1; length_left = 40 }
        open {  # to the closing bracket of the call, which may be lines below
            if (/switchxkblayout/ && place != "") { print "        in " place; place = "" }
            code = $0; gsub(/"([^"\\]|\\.)*"|\x27([^\x27\\]|\\.)*\x27/, "", code)
            depth += gsub(/\(/, "", code) - gsub(/\)/, "", code)
            if (depth <= 0 || !--length_left) open = depth = 0
        }' <<<"$CODE")
    fi
    [ -z "$lines" ] || STEPS+=("The key binding that switches the layout of Hyprland. After it Fcitx5 shows one layout and types the other. Remove it,
     or leave only one layout: $(assignment kb_layout us)
$lines")
}

find_start_hints() {
    local lines
    if [ "$FORMAT" = conf ]; then
        lines=$(awk -F '\t' '$2 ~ /^execr?(-once)?$/ && $3 !~ /kill|stop/ && $3 ~ /(^|[ \/])(fcitx5|punto)([ &;>]|$)/ { print "    " $1 }' <<<"$CODE")
    else lines=$(awk -F '\t' '/exec[a-z_]*[ \t]*\(/ && !/bind[a-z]*[ \t]*\(|kill|stop/ && /["\x27 \/](fcitx5|punto)([ &;>][^"\x27]*)?["\x27]/ { print "    " $1 }' <<<"$CODE"); fi
    [ -z "$lines" ] || HINTS+=("These lines start Fcitx5 or Punto too. They do no harm, but are no longer needed:"$'\n'"$lines")
}

find_unread_files() {
    local lines
    [ "$FORMAT" = conf ] || return 0
    lines=$(awk -F '\t' '$2 == "source" && $3 ~ /\$/ && $3 !~ /^\$HOME\/[^$]*$/ { print "    " $1 }' <<<"$CODE")
    [ -z "$lines" ] || HINTS+=("The script did not read the files that these lines include, because their names use a variable:"$'\n'"$lines")
}

find_steps() {
    FORMAT=$(config_format)
    if [ "$FORMAT" = lua ]; then
        CODE=$(lua_code) FILES_NAME="the Lua files of $HYPR"
    else
        CODE=$(CONF_READ=; conf_code "$HYPR/hyprland.conf") FILES_NAME="$HYPR/hyprland.conf and the files it includes"
    fi
    HOTKEYS=$HOTKEY_NAMES
    if "$SESSION"; then find_keyboard_steps; else find_keyboard_steps_in_files; fi
    find_variable_step
    if "$SESSION"; then find_binding_steps; fi
    find_own_steps
#{path
    if "$SESSION" && ! start_works; then
        STEPS+=("The start at the next login. The systemd unit that notices the start of Hyprland does not run. This shows why:
        systemctl --user status $WATCH.path")
    fi
#}path
    find_start_hints
    find_unread_files
}

# ----------------------------------------------------------------------------------------------------------------- the run

fcitx_files_differ() {
    local i
    for i in "${!FILES[@]}"; do
        case ${FILES[$i]} in "$CFG/fcitx5/"*) ! file_differs "$i" || return 0 ;; esac
    done
    return 1
}

anything_differs() {
    local i
    ! start_differs || return 0
    ! own_differs || return 0
    for i in "${!FILES[@]}"; do
        ! file_differs "$i" || return 0
    done
    return 1
}

has_tray() {
    [ "$(busctl --user --auto-start=no --timeout=3 get-property org.kde.StatusNotifierWatcher /StatusNotifierWatcher \
        org.kde.StatusNotifierWatcher IsStatusNotifierHostRegistered 2>/dev/null)" = "b true" ]
}

final_message() { # its beginning
    local i count=${#STEPS[@]}
    echo
    if "$SESSION" && ! fcitx_runs; then
        echo "The settings are written, but Fcitx5 did not start. Log out and log in again. If it does not run then either, this shows why:"
        printf '  systemctl --user status %s\n\n' "$FCITX_UNIT"
    fi
    if [ "$count" -gt 0 ]; then
        if [ "$count" -eq 1 ]; then echo "The script has done its part, but 1 step is still missing. Only you can do it:"
        else echo "The script has done its part, but $count steps are still missing. Only you can do them:"; fi
        for i in "${!STEPS[@]}"; do printf '\n  %s. %s\n' "$((i + 1))" "${STEPS[$i]}"; done
        printf '\nThen run this script again%s: it checks the result.\n' "$("$SESSION" || echo " in Hyprland")"
    elif ! "$SESSION"; then
        echo "$1 Now log in to Hyprland: Fcitx5 starts with the session."
    elif fcitx_runs; then
        echo "$1 Fcitx5 is running."
        echo "Check: click into a text field and press $HOTKEYS. The layout and the flag in the tray change."
        echo "Programs that were already open may need a restart."
    fi
    "$SESSION" || echo "This is no Hyprland session: the script read only the configuration files, and key bindings were not checked."
    for i in "${!HINTS[@]}"; do printf 'Note: %s\n' "${HINTS[$i]}"; done
    if "$SESSION" && ! has_tray; then
        echo "Note: the flag of the layout and the icon of Punto need a bar with a tray, for example Waybar. The hotkeys work without one."
    fi
    if "$PUNTO_HIDDEN"; then
        echo "Note: the start of Punto at login is turned off (Hidden=true) in $AUTOSTART/punto.desktop. The script leaves that as it is."
    fi
    if [ -d "$BACKUP" ]; then echo "Previous files are saved in: $BACKUP"; fi
    echo "Punto itself is a separate package: $DOWNLOADS"
    if [ ! -e "$PUNTO_ADDON" ]; then
        echo "After you install it, run this script again."
    elif "$SESSION" && fcitx_runs && punto_unknown; then
        echo "It is installed, but Fcitx5 has not loaded it yet. Log out and log in again."
    fi
}

main() {
    check_system
    check_common

    export DBUS_SESSION_BUS_ADDRESS="${DBUS_SESSION_BUS_ADDRESS:-unix:path=/run/user/$(id -u)/bus}"
    CFG=${XDG_CONFIG_HOME:-$HOME/.config}
    DATA=${XDG_DATA_HOME:-$HOME/.local/share}
    BACKUP=$HOME/.config/fcitx5-setup-backup-$(date +%Y%m%d-%H%M%S)
    HYPR=$CFG/hypr
    AUTOSTART=$CFG/autostart
    STAGE=$(mktemp -d)
    trap finish EXIT
    trap 'exit 129' HUP
    trap 'exit 130' INT
    trap 'exit 143' TERM
    trap 'exit 141' PIPE    # the reader of the output ended

    ! in_hyprland || SESSION=true
    collect_files
    if ! "$SESSION" && fcitx_runs && fcitx_files_differ; then
        die "Fcitx5 runs in another session, and its settings have to change. It would write the old ones back when it ends.
  Please run this script in Hyprland, or after that session has ended."
    fi

    step "Installing packages: ${PACKAGES[*]}"
    install_packages
    INSTALLED=true

    step "Comparing the settings"
    collect_start_files     # not before: the packages may bring the autostart file of Fcitx5
    [ -e "$START_FILE" ] || NEW_START=true
    ! punto_unknown || LOAD_PUNTO=true
    if ! anything_differs; then
        if "$SESSION" && { ! fcitx_runs || "$LOAD_PUNTO"; }; then
            step "Starting Fcitx5 again"
            reload_fcitx
            start_punto
        fi
#{path
        start_works || watch start
#}path
        find_steps
        final_message "Everything is set up already, no setting was changed."
        return
    fi

    if "$SESSION"; then
        step "Stopping Fcitx5"
        stop_fcitx
    fi
    step "Writing the settings"
    write_all
    if "$SESSION"; then
        step "Starting Fcitx5"
        # A program may have started it over D-Bus in the meantime. When that one ends, it writes its old profile.
        kill_fcitx
        write_files
        start_fcitx
        start_punto
    fi
#{target
    "$SESSION" || systemctl --user daemon-reload 2>/dev/null || true
#}target
#{path
    if "$SESSION"; then watch restart; else watch start; fi
#}path
    find_steps
    final_message "Done."
}
