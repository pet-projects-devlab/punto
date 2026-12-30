# The scenarios of the setup scripts for Hyprland: setup/test.sh reads this file inside the container and calls `inside NAME PART`. The
# session is made of stubs; the packages, Hyprland and the generator of systemd for the autostart files are the real ones.
#
# hyprland-<distro>.sh, here /root/hyprland-distro.sh, sets SYSTEM (the name in the messages), LIST (the packages), START (target or path) and
# FCITX_ENTRY (yes when the script has to make the autostart file of Fcitx5), and defines
#   other_systems   the runs that have to be refused, before anything is installed
#   own_cases       the scenarios of this distribution, after the installation

. /root/hyprland-distro.sh
readonly GENERATOR=/usr/lib/systemd/user-generators/systemd-xdg-autostart-generator
readonly FCITX_UNIT=app-org.fcitx.Fcitx5@autostart.service PUNTO_UNIT=app-punto@autostart.service
readonly UNITS=.config/systemd/user FCITX_FILE=.config/autostart/org.fcitx.Fcitx5.desktop
# The files with which the start at login is set up; START_FILE is written first.
case $START in
    target) START_FILE=$UNITS/hyprland-session.target.d/fcitx5-setup.conf START_FILES=("$START_FILE") ;;
    path)
        START_FILE=$UNITS/fcitx5-setup-hyprland.path SERVICE=$UNITS/fcitx5-setup-hyprland.service
        START_LINK=$UNITS/default.target.wants/fcitx5-setup-hyprland.path START_FILES=("$START_FILE" "$SERVICE")
        ;;
esac
readonly QUICK=PATH=/opt/quick:/usr/local/bin:/usr/bin:/bin
readonly LIVE=(PATH=/opt/session:/usr/local/bin:/usr/bin:/bin HYPRLAND_INSTANCE_SIGNATURE=test XDG_RUNTIME_DIR=/tmp/session/run)
readonly ADDON=/usr/share/fcitx5/addon/punto.conf

# The units that systemd makes from the autostart files of $home are in /tmp/units after this.
make_units() {
    rm -rf /tmp/units; mkdir -p /tmp/units; chown tester /tmp/units
    as_tester PATH=/usr/local/bin:/usr/bin "$GENERATOR" /tmp/units /tmp/units /tmp/units >/dev/null 2>&1 || true
}
# Would the unit start in this desktop? The condition is the command that systemd runs before the start.
starts_in() { # desktop, unit
    local condition
    [[ -f /tmp/units/$2 ]] || return 1
    condition=$(sed -n 's/^ExecCondition=//p' "/tmp/units/$2")
    [[ -z $condition ]] || XDG_CURRENT_DESKTOP=$1 bash -c "$condition"
}

# A Hyprland session made of stubs in /opt/session, with its state in /tmp/session:
#   log       the calls that matter, in their order
#   fcitx5    Fcitx5 runs; the content is its process number. When it ends it writes its own profile, as the real one does
#   punto     the tray program runs
#   disabled  the addon of Punto is disabled in Fcitx5
#   addons    the answer of Fcitx5 about its addons; a new Fcitx5 knows Punto when it is installed
#   kb_*      the global keyboard values; keyboards: "name|layout|variant|options" for each keyboard; binds: the answer about bindings
#   tray      a bar with a tray runs
#   manager   the environment of the systemd user manager
#   version   the version of Hyprland; stopped: the path unit does not run, dead: it cannot be started
#   interrupt the script gets a signal when Fcitx5 is stopped; interrupt2: a second one while it is started again; late: only when it runs again
make_hyprland_stubs() {
    mkdir -p /opt/session /opt/quick
    stub /opt/quick/Hyprland 'echo "Hyprland $(cat /tmp/version 2>/dev/null || echo 0.57.2) built from branch main at commit 0123 clean (a message)."'
    stub /opt/quick/sudo 'exit 0'
    stub /opt/session/sudo 'exit 0'
    stub /opt/session/hyprctl '[ -e /tmp/session/hyprland ] || exit 4
case "$*" in
    version) echo "Hyprland $(cat /tmp/session/version) built from branch main at commit 0123 clean (a message)." ;;
    # With hyprland.conf an empty value is shown as [[EMPTY]].
    "getoption input:"*) value=$(cat "/tmp/session/${2#input:}"); [ -n "$value" ] || [ ! -e /tmp/session/empty ] || value="[[EMPTY]]"
        printf "str: %s\nset: true\n" "$value" ;;
    devices) printf "mice:\n\tMouse at 1:\n\t\ta-mouse\n\t\t\tdefault speed: 0.00000\n\n\nKeyboards:\n"
        while IFS="|" read -r name layout variant options; do
            printf "\tKeyboard at 2:\n\t\t%s\n\t\t\trules: r \"\", m \"\", l \"%s\", v \"%s\", o \"%s\"\n" "$name" "$layout" "$variant" "$options"
            printf "\t\t\tactive layout index: 0\n\t\t\tactive keymap: English (US)\n\t\t\tcapsLock: no\n\t\t\tnumLock: no\n\t\t\tmain: no\n"
        done </tmp/session/keyboards
        printf "\n\nTablets:\n\n\nTouch:\n\n\nSwitches:\n\n" ;;
    binds) cat /tmp/session/binds ;;
    *) exit 1 ;;
esac'
    stub /opt/session/end_fcitx5 '[ -e /tmp/session/fcitx5 ] || exit 0
rm -f /tmp/session/fcitx5; [ ! -e "$HOME/.config/fcitx5/profile" ] || cp /tmp/session/profile "$HOME/.config/fcitx5/profile"'
    stub /opt/session/begin_fcitx5 '[ ! -e /tmp/session/fcitx5 ] || exit 0
cp "$HOME/.config/fcitx5/profile" /tmp/session/profile 2>/dev/null; echo $$ >/tmp/session/fcitx5
[ -e /tmp/session/disabled ] && addons false || addons true'
    stub /opt/session/systemctl 'case "$*" in
    *" show-environment"*) cat /tmp/session/manager; exit ;;
    *"is-active fcitx5-setup-hyprland.path") [ ! -e /tmp/session/stopped ]; exit ;;
esac
flags=; [ ! -e "$HOME/'"$START_FILE"'" ] || flags=" files:yes"
echo "systemctl $*$flags" >>/tmp/session/log
case "$*" in
    *" stop "*Fcitx5*) end_fcitx5
        if [ -e /tmp/session/interrupt ]; then rm /tmp/session/interrupt; kill -TERM $PPID; sleep 0.2; fi ;;
    *" start "*Fcitx5*)
        if [ -e /tmp/session/interrupt2 ]; then rm /tmp/session/interrupt2; kill -INT $PPID; sleep 0.2; fi
        [ -e /tmp/session/broken ] || begin_fcitx5
        if [ -e /tmp/session/late ]; then rm /tmp/session/late; kill -INT $PPID; sleep 0.2; fi ;;
    *" start "*punto*) touch /tmp/session/punto ;;
    *start*hyprland.path) [ -e /tmp/session/dead ] || rm -f /tmp/session/stopped ;;
esac'
    stub /opt/session/systemd-run 'echo "systemd-run $*" >>/tmp/session/log; case "$*" in *fcitx5*) begin_fcitx5 ;; esac'
    stub /opt/session/pkill 'echo "pkill $*" >>/tmp/session/log; end_fcitx5'
    stub /opt/session/pgrep 'for name; do :; done
[ -e "/tmp/session/$name" ] && cat "/tmp/session/$name"'
    stub /opt/session/busctl 'case "$*" in
    *GetAddonsV2*) [ -e /tmp/session/fcitx5 ] && cat /tmp/session/addons ;;
    *StatusNotifierWatcher*) [ -e /tmp/session/tray ] && echo "b true" ;;
    *) exit 1 ;;
esac'
    stub /opt/session/addons 'punto=; [ ! -e '"$ADDON"' ] || punto=",[\"punto\",\"Punto\",\"Converts \\\"text\\\", [a]\",1,true,$1,false,[],[]]"
printf "%s\n" "{\"type\":\"a(sssibbbasas)\",\"data\":[[[\"clipboard\",\"Clipboard\",\"\",1,true,false,false,[\"punto\"],[]]$punto,[\"xcb\",\"XCB\",\"\",1,true,true,false,[],[]]]]}" >/tmp/session/addons'
}
new_session() { # stopped or running: Fcitx5 at the start
    rm -rf /tmp/session; mkdir /tmp/session
    touch /tmp/session/{log,hyprland,tray,manager,binds,kb_variant,kb_options}; echo us >/tmp/session/kb_layout; echo 0.57.2 >/tmp/session/version
    mkdir -p /tmp/session/run/hypr/test; echo 1 >/tmp/session/run/hypr/test/hyprland.lock
    printf '%s\n' 'power-button|us||' 'at-translated-set-2-keyboard|us||' 'hl-virtual-keyboard-fcitx5|ru|dvorak|grp:toggle' >/tmp/session/keyboards
    cp "$home/.config/fcitx5/profile" /tmp/session/profile 2>/dev/null || true
    [[ $1 == stopped ]] || { echo 4711 >/tmp/session/fcitx5; /opt/session/addons true; }
    chown -R tester /tmp/session
}
global_keys() { # layout, variant, options: also those of all keyboards
    echo "$1" >/tmp/session/kb_layout; echo "$2" >/tmp/session/kb_variant; echo "$3" >/tmp/session/kb_options
    printf '%s\n' "power-button|$1|$2|$3" "at-translated-set-2-keyboard|$1|$2|$3" 'hl-virtual-keyboard-fcitx5|ru|dvorak|grp:toggle' >/tmp/session/keyboards
}
# A binding as Hyprland 0.57.2 prints it; a key by its code has the code in both fields.
bound() { # modifier mask, key, key code, flags, submap
    printf 'bind\n\tflags: %s\n\tmodmask: %s\n\tsubmap: %s\n\tkey: %s\n\tkeycode: %s\n\tcatchall: false\n\tdescription: \n\tdispatcher: HL.Dispatcher(exec_cmd)\n\targ: 157\n\n' \
        "${4:-}" "$1" "${5:-}" "$2" "${3:-0}" >>/tmp/session/binds
}
# The same in the format up to 0.56: the flags are letters after "bind", a key by its code has no name, and a binding of hyprland.conf shows its command.
old_bound() { # letters, modifier mask, key, key code, submap, dispatcher, argument
    printf 'bind%s\n\tmodmask: %s\n\tsubmap: %s\n\tkey: %s\n\tkeycode: %s\n\tcatchall: false\n\tdescription: \n\tdispatcher: %s\n\targ: %s\n\n' \
        "$1" "$2" "${5:-}" "$3" "${4:-0}" "${6:-exec}" "${7:-true}" >>/tmp/session/binds
}
logged() { grep -nF -- "$1" /tmp/session/log | head -n 1 | cut -d: -f1; }
before() { [[ -n $(logged "$1") && -n $(logged "$2") && $(logged "$1") -lt $(logged "$2") ]] || problem "not in this order: $1, $2"; }

# A home folder where everything is set up already: a copy of the first one.
ready() { rm -rf /home/tester/case; new_home /home/tester/case; cp -a /home/tester/.config /home/tester/.local "$home/"; [[ ! -e /home/tester/.xinputrc ]] || cp -a /home/tester/.xinputrc "$home/"; }
fresh() { rm -rf /home/tester/case; new_home /home/tester/case; }
conf() { put_file "$home/.config/hypr/${1:-hyprland.conf}"; }
lua() { put_file "$home/.config/hypr/${1:-hyprland.lua}"; }
all_ready() { exits 0; says_not "still missing"; says "Fcitx5 is running"; }
one_missing() { exits 0; says "still missing"; says "run this script again"; says_not "Everything is set up"; says_not "Fcitx5 is running."; }
nothing_done() {
    fails
    is "$(packages | sha256sum)" "$packages_before"
    still "$home" "$home_before"
}
os_release() { rm -f /etc/os-release; sed "$@" /root/os-release >/etc/os-release; }


inside() { # name, part
    distro=$1 script=fcitx5-setup-$1.sh failed=0 home=/home/tester
    [[ $2 == first ]] || stub /usr/local/bin/punto 'exit 0'      # Punto is installed
    "part_$2"
    echo "end of $2"
    exit "$failed"
}

# ----------------------------------------------------------------------------------- refused, the first run; the other parts start after it
part_first() {
    local config file first package folder expected=() target=/usr/lib/systemd/user/hyprland-session.target
    cp -L /etc/os-release /root/os-release
    make_hyprland_stubs

    packages_before=$(packages | sha256sum); home_before=$(state "$home")
    other_systems
    os_release ''
    check "Hyprland script refuses another system"

    code=0; HOME=$home bash "$home/$script" >/tmp/out 2>&1 || code=$?
    nothing_done; says "normal user"
    check "Hyprland script refuses root"

    mkdir /root/away; mv /usr/bin/[Hh]yprland /root/away/; run; mv /root/away/* /usr/bin/
    nothing_done; says "Hyprland is not installed"; says "$FROM"
    if [[ $START == target ]]; then
        mv "$target" /root/; run; mv "/root/${target##*/}" "$target"
        nothing_done; says "too old"; says "$UPDATE_WITH"
    fi
    check "Missing or old Hyprland is refused"

    mkdir -p /opt/stub; stub /opt/stub/sudo '[ "$*" = true ]'
    fresh; echo old | put_file "$home/.config/fcitx5/config"; first=$(state "$home")
    run PATH=/opt/stub:/usr/bin:/bin; fails; still "$home" "$first"; says "packages were not installed"
    case $distro in arch-* | manjaro-*) says "sudo pacman -Syu" ;; esac
    check "Failed installation on Hyprland changes no settings"

    home=/home/tester
    run; exits 0
    check "Script works as a single file"
    for package in $LIST; do want installed "$package"; done
    config=$home/.config
    is "$(grep -E '^(Name|DefaultIM|Default Layout)=' "$config/fcitx5/profile" | xargs)" \
        "$(echo 'Name="Группа 1" Default Layout=us DefaultIM=keyboard-ru Name=keyboard-us Name=keyboard-ru' | xargs)"
    is "$(section Hotkey/TriggerKeys)" '0=Control+Shift_L 1=Shift+Control_L'; is "$(section Hotkey/EnumerateForwardKeys)" '0=Super+space'
    want grep -qx 'ShareInputState=All' "$config/fcitx5/config"
    for file in us ru; do
        want grep -q '</svg>' "$home/.local/share/icons/hicolor/scalable/apps/punto-flag-$file.svg"
        want grep -qx "Icon=punto-flag-$file" "$home/.local/share/fcitx5/inputmethod/keyboard-$file.conf"
    done
    want_not test -e "$home/.local/bin/fcitx5-layout-osd"; want_not test -e "$config/environment.d"
    expected=(.config/autostart/punto.desktop .config/fcitx5/config .config/fcitx5/profile "${START_FILES[@]}")
    [[ $FCITX_ENTRY != yes ]] || expected+=("$FCITX_FILE")
    is "$(cd "$home" && find .config -type f | sort | xargs)" "$(printf '%s\n' "${expected[@]}" | sort | xargs)"
    check "Hyprland settings are written"

    says "log in to Hyprland"; says "key bindings were not checked"; says_not "Fcitx5 is running"; is "$(backups)" ''
    says "https://github.com/pet-projects-devlab/punto/releases"; says_not "or log out and log in"     # an old user manager may not know its unit
    make_units; want starts_in Hyprland "$FCITX_UNIT"
    if [[ $START == target ]]; then     # the names in the drop-in are those of the units that systemd makes
        is "$(sed -n 's/^Wants=//p' "$home/$START_FILE")" "$FCITX_UNIT $PUNTO_UNIT"
    fi
    # A session of another user, or a Hyprland that has ended, is no session.
    fresh; new_session stopped; rm /tmp/session/hyprland; run "${LIVE[@]}"; exits 0; says "log in to Hyprland"; want_not test -e /tmp/session/fcitx5
    check "Outside a Hyprland session"

    home=/home/tester; make_units; want_not test -e "/tmp/units/$PUNTO_UNIT"
    stub /usr/local/bin/punto 'exit 0'; make_units
    want starts_in Hyprland "$PUNTO_UNIT"; want starts_in KDE "$PUNTO_UNIT"; want_not starts_in GNOME "$PUNTO_UNIT"
    rm /usr/local/bin/punto
    check "Punto missing at the first run"

    first=$(state "$home"); run; exits 0; says "Everything is set up already"; still "$home" "$first"; is "$(backups)" ''
    check "Second Hyprland run changes nothing - without a session"
}

# ------------------------------------------------------------------------------------------------------------------- files of the user
part_files() {
    local file first folder
    # Fcitx5 writes its files again with comments and other empty values.
    sed -i 's/^Layout=$/# Layout=/' "$home/.config/fcitx5/profile"
    first=$(state "$home"); run "$QUICK"; exits 0; still "$home" "$first"; is "$(backups)" ''
    ready; new_session running; touch /tmp/session/punto; first=$(state "$home")
    run "${LIVE[@]}"; all_ready; says "Everything is set up already"; still "$home" "$first"
    is "$(cat /tmp/session/fcitx5)" 4711; is "$(cat /tmp/session/log)" ''; is "$(backups)" ''
    check "Second Hyprland run changes nothing"

    # A name with a space, own files, another drop-in; ~/.config/hypr and ~/.config/autostart are links into a folder of dotfiles.
    rm -rf "/home/tester/my home"; new_home "/home/tester/my home"
    for file in fcitx5/config fcitx5/profile "${START_FILE#.config/}"; do echo "old $file" | put_file "$home/.config/$file"; done
    printf '[Unit]\nWants=mine.service\n' | put_file "$home/$UNITS/hyprland-session.target.d/mine.conf"
    printf '[Desktop Entry]\nType=Application\nExec=punto\nOnlyShowIn=KDE;\n' | put_file "$home/dotfiles/autostart/punto.desktop"
    printf 'hl.config({ input = {\n  kb_layout = "us,ru",\n  kb_options = "grp:alt_shift_toggle",\n} })\n' | put_file "$home/dotfiles/hypr/hyprland.lua"
    echo '# old' | put_file "$home/dotfiles/hypr/hyprland.conf"
    as_tester ln -s ../dotfiles/autostart "$home/.config/autostart"; as_tester ln -s ../dotfiles/hypr "$home/.config/hypr"
    cp -aL "$home/.config" /tmp/before; first=$(state "$home/dotfiles/hypr")
    run "$QUICK"; exits 0; folder=$(backups)
    [[ $folder =~ /fcitx5-setup-backup-[0-9]{8}-[0-9]{6}$ ]] || problem "backup folder: $folder"
    says "$folder"
    for file in fcitx5/config fcitx5/profile "${START_FILE#.config/}" autostart/punto.desktop; do want cmp "/tmp/before/$file" "$folder/.config/$file"; done
    is "$(find "$folder" -type f | wc -l)" 4
    want cmp "/tmp/before/${UNITS#.config/}/hyprland-session.target.d/mine.conf" "$home/$UNITS/hyprland-session.target.d/mine.conf"
    want test -L "$home/.config/autostart"; want grep -qx 'OnlyShowIn=KDE;Hyprland;' "$home/dotfiles/autostart/punto.desktop"
    says ".config/hypr/hyprland.lua:3"
    still "$home/dotfiles/hypr" "$first"
    first=$(state "$home"); run "$QUICK"; exits 0; still "$home" "$first"
    # Other folders for settings and data.
    fresh; rm -rf /srv/conf /srv/data; install -d -o tester /srv/conf /srv/data
    echo old | put_file /srv/conf/fcitx5/profile; echo 'hl.config({ input = { kb_layout = "ru" } })' | put_file /srv/conf/hypr/hyprland.lua
    run "$QUICK" XDG_CONFIG_HOME=/srv/conf XDG_DATA_HOME=/srv/data; exits 0
    want test -s "/srv/conf/${START_FILE#.config/}"; want test -s /srv/conf/autostart/punto.desktop; want_not test -e "$home/.config/fcitx5"
    is "$(cat "$(backups)/outside-home/srv/conf/fcitx5/profile")" old; says "/srv/conf/hypr/hyprland.lua:1"
    fresh; as_tester mkdir -p "$home/.config/autostart"; as_tester ln -s "$home/dotfiles/punto.desktop" "$home/.config/autostart/punto.desktop"
    run "$QUICK"; exits 0; want grep -q '^OnlyShowIn=KDE;Hyprland;' "$home/dotfiles/punto.desktop"; want test -L "$home/.config/autostart/punto.desktop"
    check "Files of the user are saved on Hyprland"
}

part_copies() {
    local change file first folder kind lines name unit entry want_starts
    # --- copies of the autostart files: what is in the file, where it starts before and after, for Fcitx5 and for Punto
    stub /usr/local/bin/punto 'exit 0'
    local desktops=(Hyprland KDE GNOME sway) name unit entry kind lines all_fcitx=() all_punto=()
    while IFS='|' read -r kind lines; do
        for name in org.fcitx.Fcitx5 punto; do
            unit=app-$name@autostart.service entry=.config/autostart/$name.desktop
            fresh
            printf "[Desktop Entry]\nType=Application\nName=Mine\nExec=/usr/bin/true\n$lines\n[Desktop Action x]\nOnlyShowIn=KDE;\n" | put_file "$home/$entry"
            cp "$home/$entry" /tmp/changed; make_units; want_starts=
            for folder in "${desktops[@]}"; do ! starts_in "$folder" "$unit" 2>/dev/null || want_starts+=" $folder"; done
            run "$QUICK"; exits 0
            if [[ $kind == here || ($kind == hidden && $name == punto) ]]; then
                want cmp /tmp/changed "$home/$entry"; is "$(backups)" ''
            else
                want cmp /tmp/changed "$(backups)/$entry"
                want_starts=" Hyprland${want_starts/ Hyprland/}"
                [[ $kind == hidden ]] || want grep -qx Name=Mine "$home/$entry"
            fi
            make_units; change=
            for folder in "${desktops[@]}"; do ! starts_in "$folder" "$unit" 2>/dev/null || change+=" $folder"; done
            [[ $change == "$want_starts" ]] || problem "$name, $lines: starts in$change instead of$want_starts"
            first=$(state "$home"); run "$QUICK"; exits 0; still "$home" "$first"
            if [[ $name == punto ]]; then all_punto+=("${problems[@]}"); else all_fcitx+=("${problems[@]}"); fi
            problems=()
        done
    done <<'EOF'
hidden|Hidden=true
other|OnlyShowIn=KDE;
other|OnlyShowIn=KDE;sway
other|OnlyShowIn = GNOME;
other|NotShowIn=GNOME;Hyprland;
other|NotShowIn=Hyprland
here|OnlyShowIn=Hyprland;KDE;
here|NotShowIn=GNOME;
here|OnlyShowIn=
here|Comment=nothing
EOF
    problems=("${all_fcitx[@]}")
    # A link to /dev/null hides it too.
    fresh; as_tester mkdir -p "$home/.config/autostart"; as_tester ln -s /dev/null "$home/.config/autostart/org.fcitx.Fcitx5.desktop"
    run "$QUICK"; exits 0; make_units; want starts_in Hyprland "$FCITX_UNIT"; want_not starts_in KDE "$FCITX_UNIT"; want test -c /dev/null
    want test -e "$(backups)/.config/autostart/org.fcitx.Fcitx5.desktop"
    check "Hidden autostart file of Fcitx5 is replaced"
    problems=("${all_punto[@]}")
    check "Own autostart file of Punto keeps its desktops"

    fresh; printf '[Desktop Entry]\nType=Application\nExec=punto\nHidden=true\n' | put_file "$home/.config/autostart/punto.desktop"
    first=$(cat "$home/.config/autostart/punto.desktop"); touch "$ADDON"; new_session stopped
    run "${LIVE[@]}"; all_ready; is "$(cat "$home/.config/autostart/punto.desktop")" "$first"
    want_not test -e /tmp/session/punto; says "Hidden=true"; says "autostart/punto.desktop"; rm "$ADDON"
    check "Punto turned off by the user stays off"
}

# --------------------------------------------------------------------------------------------------------------- the running session
part_session() {
    local change first
    # Fcitx5 runs in the session of another desktop.
    fresh; echo old | put_file "$home/.config/fcitx5/profile"; new_session running; first=$(state "$home")
    run PATH=/opt/session:/usr/local/bin:/usr/bin:/bin; fails; still "$home" "$first"
    is "$(cat /tmp/session/fcitx5)" 4711; is "$(cat /tmp/session/log)" ''; says "another session"; says "run this script in Hyprland"
    # Its files are right already: only the start files are written, and it stays.
    ready; rm -r "$home/.config/systemd" "$home/.config/autostart"; new_session running
    run PATH=/opt/session:/usr/local/bin:/usr/bin:/bin; exits 0; want test -s "$home/$START_FILE"
    is "$(cat /tmp/session/fcitx5)" 4711; want_not grep -qE 'Fcitx5|punto|pkill' /tmp/session/log; is "$(backups)" ''
    check "Fcitx5 of another session is not touched"

    # Fcitx5 was started by the user, so stopping the unit does not end it.
    for change in unit hook; do
        fresh; echo old | put_file "$home/.config/fcitx5/profile"; new_session running; touch "$ADDON"; /opt/session/addons true
        [[ $change != hook ]] || sed -i 's/^    \*" stop ".*Fcitx5\*) end_fcitx5/    *" stop "*Fcitx5*)/' /opt/session/systemctl
        run "${LIVE[@]}"; all_ready
        want grep -q '^Name=keyboard-ru' "$home/.config/fcitx5/profile"
        want_not grep -qx 4711 /tmp/session/fcitx5; want test -e /tmp/session/punto
        before "stop $FCITX_UNIT" "daemon-reload files:yes"; before "daemon-reload files:yes" "start $FCITX_UNIT"; before "start $FCITX_UNIT" "start $PUNTO_UNIT"
        [[ $change != hook ]] || want grep -q '^pkill .*-x fcitx5' /tmp/session/log
        says "Left Ctrl+Shift or Super+Space"; says_not "log in again"; says_not "log out"
        make_hyprland_stubs
    done
    rm "$ADDON"
    check "Works at once in Hyprland - in a session of stubs"

    touch "$ADDON"
    for change in signal 'second signal' 'late signal' error output 'hidden copy'; do
        fresh; new_session running; echo old | put_file "$home/.config/fcitx5/config"
        case $change in
            signal) touch /tmp/session/interrupt ;;
            'second signal') touch /tmp/session/interrupt /tmp/session/interrupt2 ;;
            'late signal') touch /tmp/session/late ;;
            error) as_tester touch "$home/.local" ;;
            'hidden copy') # there is no unit yet when the signal comes
                touch /tmp/session/interrupt /tmp/session/broken
                printf '[Desktop Entry]\nHidden=true\n' | put_file "$home/.config/autostart/org.fcitx.Fcitx5.desktop" ;;
        esac
        if [[ $change == output ]]; then
            (cd / && sudo -u tester env -i "HOME=$home" LANG=C.UTF-8 "${LIVE[@]}" bash "/home/tester/$script" 2>/dev/null </dev/null |
                sed '/Stopping Fcitx5/q' >/tmp/out) || true
        else
            run "${LIVE[@]}"; fails; says "run the script again"
        fi
        want test -e /tmp/session/fcitx5; want_not test -e /tmp/session/interrupt
        # Otherwise the next run would find everything in place and leave the tray program off.
        [[ ! -e $home/$START_FILE ]] || want test -e /tmp/session/punto
        [[ ${#problems[@]} -eq 0 ]] || problem "in the case: $change"
    done
    rm "$ADDON"
    check "Interrupted Hyprland run starts Fcitx5 again"

    ready; new_session running; touch /tmp/session/broken; global_keys us '' grp:toggle; echo old | put_file "$home/.config/fcitx5/config"
    run "${LIVE[@]}"; exits 0; says "still missing"; says "Fcitx5 did not start"
    global_keys us '' ''; run "${LIVE[@]}"; exits 0; says "Fcitx5 did not start"; says_not "Fcitx5 is running"
    check "Works at once in Hyprland - a failed start is reported"
}

part_punto() {
    local change first file
    for change in running stopped; do
        ready; new_session "$change"; touch "$ADDON"; first=$(state "$home")
        run "${LIVE[@]}"; all_ready; says "no setting was changed"; want_not grep -qx 4711 /tmp/session/fcitx5
        want test -e /tmp/session/punto; is "$(backups)" ''; is "$(state "$home")" "$first"
        before daemon-reload "start $FCITX_UNIT"
        rm "$ADDON"
    done
    check "Punto is loaded by another Hyprland run - in a session of stubs"

    touch "$ADDON"
    # Quit writes Enabled=False into the settings of Punto; an addon can also be disabled in Fcitx5.
    for change in 'nothing changed' 'settings changed' 'Fcitx5 ended' 'addon disabled' 'new and off'; do
        ready; new_session running; printf 'Enabled=False\n' | put_file "$home/.config/fcitx5/conf/punto.conf"
        case $change in
            'settings changed') sed -i 's/Super+space/Alt+space/' "$home/.config/fcitx5/config" ;;
            'Fcitx5 ended') rm /tmp/session/fcitx5 ;;
            'addon disabled') rm "$home/.config/fcitx5/conf/punto.conf" "$home/$START_FILE"; touch /tmp/session/disabled; /opt/session/addons false ;;
            'new and off') rm "$home/$START_FILE" ;;
        esac
        run "${LIVE[@]}"; all_ready
        want_not test -e /tmp/session/punto; want test -e /tmp/session/fcitx5
        [[ ${#problems[@]} -eq 0 ]] || problem "in the case: $change"
    done
    # The tray program was killed, not ended by its menu.
    ready; new_session running; sed -i 's/Super+space/Alt+space/' "$home/.config/fcitx5/config"; run "${LIVE[@]}"; all_ready; want_not test -e /tmp/session/punto
    # A tray program that runs is not stopped: started again it would turn Punto on.
    ready; new_session running; touch /tmp/session/punto; rm "$home/$START_FILE"; run "${LIVE[@]}"; all_ready
    want test -e /tmp/session/punto; want_not grep -q "$PUNTO_UNIT" /tmp/session/log
    rm "$ADDON"
    check "Punto that the user ended stays off"

    ready; new_session running; rm /tmp/session/tray; run "${LIVE[@]}"; all_ready; says "bar with a tray"; says Waybar; says "hotkeys work without"
    touch /tmp/session/tray; run "${LIVE[@]}"; says_not "bar with a tray"
    check "Session without a tray"

    ready
    lua <<'EOF'
hl.on("hyprland.start", function ()
  hl.exec_cmd("waybar")
  hl.exec_cmd("fcitx5 -d")
  hl.exec_cmd("uwsm app -- punto")
  -- hl.exec_cmd("fcitx5 -r")
end)
hl.bind("SUPER + P", hl.dsp.exec_cmd("punto"))
hl.exec_cmd("fcitx5-remote -o")
hl.exec_cmd("pkill -x punto; systemctl --user stop punto")
EOF
    new_session running; run "${LIVE[@]}"; all_ready; says "no longer needed"; says "hyprland.lua:3"; says "hyprland.lua:4"
    for file in 2 6 8 9 10; do says_not "hyprland.lua:$file"; done
    check "Start by the user stays harmless - the lines are named"
}

# ------------------------------------------------------------------------------------------------------------------ the missing steps
part_keyboard() {
    local change first
    # keyboard: "layout|variant|options|new lines, separated by ;"
    local layout variant options edits edit harmful=() harmless=() unchanged=() variables=() others=()
    while IFS='|' read -r layout variant options edits; do
        ready; new_session running; global_keys "$layout" "$variant" "$options"
        printf 'hl.config({\n    input = {\n        kb_layout  = "%s",\n        kb_variant = "%s",\n        kb_options = "%s",\n    },\n})\n' "$layout" "$variant" "$options" | lua
        first=$(state "$home")
        for change in session files; do
            if [[ $change == session ]]; then run "${LIVE[@]}"; else run "$QUICK"; says "only the configuration files"; fi
            if [[ -n $edits ]]; then
                exits 0; says "still missing"; says_not "Everything is set up"
                while IFS= read -r edit; do says "$edit"; done < <(tr ';' '\n' <<<"$edits")
                for edit in kb_layout:3 kb_variant:4 kb_options:5; do
                    if [[ $edits == *"${edit%:*} = "* ]]; then says "hyprland.lua:${edit#*:}"; else says_not "hyprland.lua:${edit#*:}"; fi
                done
            else
                exits 0; says_not "still missing"; says_not kb_
            fi
        done
        [[ ${#problems[@]} -eq 0 ]] || problem "in the case: $layout|$variant|$options"
        if [[ -n $edits ]]; then harmful+=("${problems[@]}"); else harmless+=("${problems[@]}"); fi
        problems=(); still "$home" "$first"; unchanged+=("${problems[@]}"); problems=()
    done <<'EOF'
us|||
us,ru|||
us , ru|,phonetic|compose:ralt, grp_led:scroll|
us,ru||grp:ctrl_shift_toggle|kb_options = ""
us||grp:ctrl_shift_toggle|kb_options = ""
us,ru||compose:ralt , grp:alt_shift_toggle ,caps:escape|kb_options = "compose:ralt,caps:escape"
us||caps:escape,grp:win_space_toggle,grp:toggle|kb_options = "caps:escape"
ru,us|||kb_layout = "us"
ru|||kb_layout = "us"
us|dvorak||kb_variant = ""
ru,us|,dvorak|grp:toggle,compose:ralt|kb_layout = "us";kb_variant = "";kb_options = "compose:ralt"
EOF
    problems=("${harmful[@]}")
    # A single keyboard with values of its own. The virtual one of Fcitx5 has the worst values in every case here and is never named.
    ready; new_session running; echo 'my-second-keyboard|ru|dvorak|' >>/tmp/session/keyboards
    printf 'hl.device({\n  name = "my-second-keyboard",\n  kb_layout = "ru",\n})\n' | lua
    run "${LIVE[@]}"; one_missing; says my-second-keyboard; says 'kb_layout = "us"'; says 'kb_variant = ""'; says "hyprland.lua:3"
    says_not at-translated; says_not hl-virtual
    ready; new_session running; global_keys us,ru '' grp:toggle; echo 'my-second-keyboard|us||grp:toggle' >>/tmp/session/keyboards
    run "${LIVE[@]}"; one_missing; says "1 step"; says_not my-second-keyboard
    check "Harmful keyboard settings are named"
    # Two settings in one line, read without a session.
    ready; echo 'hl.config({ input = { kb_layout = "us" } }) hl.device({ kb_layout = "ru" })' | lua; run "$QUICK"; exits 0; says "still missing"; says 'now "ru"'
    problems=("${harmless[@]}")
    ready; new_session running; echo 'my-second-keyboard|us,ru||compose:ralt' >>/tmp/session/keyboards; run "${LIVE[@]}"; all_ready; says_not my-second
    check "Harmless keyboard settings are not named"

    # The line may be in a second file, in a comment, or nowhere.
    ready; new_session running; global_keys us,ru '' grp:toggle
    printf 'require("keys")\n-- kb_options = "grp:toggle"\n--[[ kb_options = "grp:toggle"\n kb_options = "grp:toggle" ]]\n' | lua
    printf 'return {\n  text = "--", kb_layout = "us,ru", kb_options = '"'grp:toggle'"' -- mine\n}\n' | lua 'my parts/keys.lua'
    run "${LIVE[@]}"; one_missing; says "my parts/keys.lua:2"; says_not "hyprland.lua:"
    rm "$home/.config/hypr/my parts/keys.lua"; run "${LIVE[@]}"; one_missing; says_not "hyprland.lua:"; says "No line"; says "hyprctl getoption input:kb_options"
    printf 'local o = "grp:toggle"\nhl.config({ input = { kb_options = o } })\n' | lua; run "${LIVE[@]}"; one_missing; says "No line"
    printf 'hl.config({ input = { kb_options = "grp:other" } })\n' | lua; run "${LIVE[@]}"; one_missing; says "No line"
    check "Place of the setting is named honestly"
    problems=("${unchanged[@]}")
    ready; new_session running; echo x | lua secret.lua; chmod 000 "$home/.config/hypr/secret.lua"; rm /tmp/session/manager
    run "${LIVE[@]}"; all_ready
    check "Hyprland configuration is not changed"
}

part_variables() {
    local change file options edit variables=() others=()
    # --- variables: "file|line|harmful?"
    while IFS='|' read -r change file options; do
        ready; new_session running
        touch /etc/environment; cp /etc/environment /root/environment
        if [[ $file == /* ]]; then printf '# GTK_IM_MODULE=xim\n%s\n' "$options" >"$file"
        elif [[ $file == *.lua ]]; then printf -- '-- hl.env("GTK_IM_MODULE", "xim")\n%s\n' "$options" | put_file "$home/$file"
        else printf '# GTK_IM_MODULE=xim\n%s\n' "$options" | put_file "$home/$file"; fi
        for edit in session files; do
            if [[ $edit == session ]]; then run "${LIVE[@]}"; else run "$QUICK"; fi
            if [[ $change == harmful ]]; then
                exits 0; says "still missing"; says_not "Everything is set up"; says "$file:2"; says_not "$file:1"
                says Firefox; says '"wayland"'; says "log in again"
            else
                exits 0; says_not IM_MODULE; says_not "still missing"
            fi
        done
        cp /root/environment /etc/environment
        [[ ${#problems[@]} -eq 0 ]] || problem "in the case: $file, $options"
        if [[ $change == harmful ]]; then variables+=("${problems[@]}"); else others+=("${problems[@]}"); fi
        problems=()
    done <<'EOF'
harmful|.config/hypr/hyprland.lua|hl.env("GTK_IM_MODULE", "fcitx")
harmful|.config/environment.d/im.conf|GTK_IM_MODULE=fcitx
harmful|.config/uwsm/env|export GTK_IM_MODULE="fcitx"
harmful|.config/uwsm/env-hyprland|export QT_IM_MODULE=fcitx GTK_IM_MODULE=xim # old
harmful|.profile|export GTK_IM_MODULE=fcitx
harmful|.bash_profile|  export GTK_IM_MODULE='fcitx'
harmful|.zprofile|GTK_IM_MODULE=ibus; export GTK_IM_MODULE
harmful|/etc/environment|GTK_IM_MODULE=fcitx
harmful|.profile|GTK_IM_MODULE=wayland GTK_IM_MODULE=fcitx
harmless|.profile|export QT_IM_MODULE=fcitx # GTK_IM_MODULE=fcitx breaks things
harmless|.config/hypr/hyprland.lua|hl.env("GTK_IM_MODULE", "wayland") hl.env("QT_IM_MODULE", "fcitx")
harmless|.config/hypr/hyprland.lua|-- hl.env("GTK_IM_MODULE", "fcitx")
harmless|.config/environment.d/im.conf|GTK_IM_MODULE=wayland
harmless|.config/environment.d/im.conf|GTK_IM_MODULE=
harmless|.config/environment.d/im.conf|MY_GTK_IM_MODULE=fcitx
harmless|.profile|export QT_IM_MODULE=fcitx XMODIFIERS=@im=fcitx QT_IM_MODULES="wayland;fcitx"
harmless|/etc/environment|QT_IM_MODULE=fcitx
EOF
    problems=("${variables[@]}")
    ready; new_session running; run "${LIVE[@]}" GTK_IM_MODULE=fcitx; one_missing; says "GTK_IM_MODULE"; says "log in again"; says "None of the files"
    echo 'GTK_IM_MODULE=fcitx' >/tmp/session/manager; run "${LIVE[@]}"; one_missing; says "None of the files"
    run "$QUICK" GTK_IM_MODULE=fcitx; exits 0; says_not IM_MODULE    # the variable of another desktop
    check "Harmful variable is named"
    problems=("${others[@]}")
    ready; new_session running; echo 'QT_IM_MODULE=fcitx' >/tmp/session/manager
    run "${LIVE[@]}" GTK_IM_MODULE=wayland QT_IM_MODULE=fcitx XMODIFIERS=@im=fcitx 'QT_IM_MODULES=wayland;fcitx'; all_ready; says_not IM_MODULE; says_not XMODIFIERS
    check "Harmless variables are not named"
}

part_bindings() {
    local change file options first
    # --- key bindings
    ready; new_session running; bound 64 Q; bound 0 Pause; run "${LIVE[@]}"; one_missing; says "binding on Pause"; says "last word"
    ready; new_session running; bound 0 code:127 127 locked; run "${LIVE[@]}"; one_missing; says "binding on Pause"
    ready; new_session running; bound 0 Pause; printf 'hl.bind("Pause", x)\n' | lua; run "$QUICK"; exits 0; says_not "binding on"
    ready; new_session running; printf '[ConvertKeys]\n0=Control+Alt+F12\n' | put_file "$home/.config/fcitx5/conf/punto.conf"
    bound 12 F12; run "${LIVE[@]}"; one_missing; says "Ctrl+Alt+F12"
    # A binding that switches the layout of Hyprland does harm when there is a second one. It may stand in one line, in two, or in a function.
    for change in '' '\n  ' ' function ()\n  hl.notify(")")\n '; do
        ready; new_session running; global_keys us,ru '' ''; bound 64 F1
        printf "local x\nhl.bind(\"SUPER + F1\",$change hl.dsp.exec_cmd(\"hyprctl switchxkblayout all next\"))\nhl.bind(\"F2\", x)\n" | lua
        run "${LIVE[@]}"; one_missing; says "hyprland.lua:2"; says_not "hyprland.lua:5"; says "switches the layout"
    done
    check "Harmful key binding is named"

    ready; new_session running; bound 64 SPACE; run "${LIVE[@]}"; all_ready; says "binding on Super+Space"; says "press Left Ctrl+Shift."; says_not "or Super+Space"
    while IFS='|' read -r change file options; do
        ready; new_session running; bound "$change" "$file"; run "${LIVE[@]}"; all_ready; says "binding on $options"; says "Left Ctrl+Shift or Super+Space"
    done <<'EOF'
1|Pause|Shift+Pause
8|pause|Alt+Pause
4|Break|Ctrl+
5|Pause|Ctrl+Shift+Pause
EOF
    # Punto has two keys for the last word, and one is free.
    ready; new_session running; printf '[ConvertKeys]\n0=Pause\n1=F12\n' | put_file "$home/.config/fcitx5/conf/punto.conf"; bound 0 Pause
    run "${LIVE[@]}"; all_ready; says "binding on Pause"
    check "Binding on another hotkey is a hint"

    ready; new_session running; global_keys us '' ''; bound 64 Pause; bound 0 Pause 0 non_consuming; bound 0 Pause 0 '' resize; bound 0 F12
    printf 'hl.bind("SUPER + F1", hl.dsp.exec_cmd("hyprctl switchxkblayout all next"))\n' | lua
    run "${LIVE[@]}"; all_ready; says_not binding
    ready; new_session running; printf '[ConvertKeys]\n0=F12\n' | put_file "$home/.config/fcitx5/conf/punto.conf"; bound 0 Pause; run "${LIVE[@]}"; all_ready; says_not binding
    run "$QUICK"; exits 0; says "key bindings were not checked"
    check "Limits of the binding check are kept honest"

    # The user makes the edit and runs the script again.
    ready; new_session running; global_keys us,ru '' 'compose:ralt,grp:toggle'
    printf 'hl.config({ input = {\n  kb_layout = "us,ru",\n  kb_options = "compose:ralt,grp:toggle",\n} })\nhl.env("GTK_IM_MODULE", "fcitx")\n' | lua
    bound 0 Pause; echo GTK_IM_MODULE=fcitx >/tmp/session/manager
    run "${LIVE[@]}"; one_missing; says "3 steps"
    global_keys us,ru '' compose:ralt; sed -i 's/,grp:toggle//; /GTK_IM/d' "$home/.config/hypr/hyprland.lua"; : >/tmp/session/binds; : >/tmp/session/manager
    first=$(state "$home"); : >/tmp/session/log; run "${LIVE[@]}"; all_ready; says "Everything is set up already"; still "$home" "$first"; is "$(cat /tmp/session/log)" ''
    check "Another run confirms the edit - in a session of stubs"
}

# ---------------------------------------------------------------------------------------------------- the formats of the configuration
use_version() { # the older ones answer with [[EMPTY]]
    echo "$1" >/tmp/version; [[ ! -d /tmp/session ]] || echo "$1" >/tmp/session/version
    case $1 in 0.5[3-6].*) touch /tmp/session/empty ;; esac
}

part_formats() {
    local version files expected first change line options

    while IFS='|' read -r version files expected; do
        ready; new_session running; use_version "$version"
        [[ $files == *lua* ]] && echo 'hl.config({ input = { kb_layout = "de" } })' | lua
        [[ $files == *conf* ]] && echo 'input:kb_layout = ru' | conf
        run "$QUICK"; exits 0
        case $expected in lua) says 'hyprland.lua:1' ;; conf) says 'hyprland.conf:1' ;; none) says_not "still missing" ;; esac
        [[ $expected == lua ]] || says_not 'hyprland.lua:1'
        [[ $expected == conf ]] || says_not 'hyprland.conf:1'
        # In a session the value comes from Hyprland, the file only gives its place.
        [[ $expected != lua ]] || global_keys de '' ''
        [[ $expected != conf ]] || global_keys ru '' ''
        run "${LIVE[@]}"
        case $expected in lua) one_missing; says 'hyprland.lua:1' ;; conf) one_missing; says 'hyprland.conf:1' ;; none) all_ready ;; esac
        [[ ${#problems[@]} -eq 0 ]] || problem "in the case: $version with $files"
    done <<'EOF'
0.53.3|lua conf|conf
0.53.3|lua|none
0.54.0|lua conf|conf
0.55.2|lua conf|lua
0.55.2|conf|conf
0.56.0|conf|conf
0.57.2|lua conf|lua
0.57.2|conf|none
0.100.1|lua conf|lua
1.0.0|lua conf|lua
EOF
    check "Format follows the version"

    ready; new_session running; use_version 0.53.3
    conf <<'EOF'
# input:kb_layout = de
$folder = parts
source = ~/.config/hypr/parts/*.conf
source = ./my folder/keys.conf
source = hyprland.conf
source = missing.conf
source = $folder/unused.conf
source = $HOME/.config/hypr/home/b.conf
input {
    kb_layout = us,ru # two of them
    kb_options = grp:alt_shift_toggle,compose:ralt
    touchpad {
        natural_scroll = true
    }
}
env = GTK_IM_MODULE,wayland
env = QT_IM_MODULE,fcitx
EOF
    echo 'input:kb_variant=dvorak' | conf parts/a.conf; echo 'device[one]:kb_options=grp:toggle' | conf home/b.conf
    printf 'device {\n    name = my-second-keyboard\n    kb_layout = ru\n}\n' | conf 'my folder/keys.conf'
    echo 'input:kb_layout = de' | conf unused.conf; echo 'input:kb_layout = de' | conf parts/unused.txt
    first=$(state "$home")
    global_keys us,ru dvorak grp:alt_shift_toggle,compose:ralt; echo 'my-second-keyboard|ru|dvorak|grp:alt_shift_toggle,compose:ralt' >>/tmp/session/keyboards
    for change in session files; do
        if [[ $change == session ]]; then run "${LIVE[@]}"; one_missing 2; else run "$QUICK"; exits 0; says "still missing"; fi
        says 'kb_options = compose:ralt'; says '/hyprland.conf:11'; says 'parts/a.conf:1'; says 'did not read'; says '/hyprland.conf:7'; says 'my folder/keys.conf:3'; says 'kb_layout = us'
        says_not 'kb_layout = "'; says_not 'hyprland.conf:1"'; says_not 'hyprland.conf:10'; says_not unused; [[ $change == session ]] || says 'home/b.conf:1'; says_not IM_MODULE; says_not .lua
        grep -qE '^ *kb_variant =$' /tmp/out || problem "no line for an empty kb_variant"
    done
    still "$home" "$first"
    # A value of a variable, and a file that cannot be read: said honestly.
    ready; new_session running; use_version 0.53.3; global_keys us '' grp:toggle
    printf '$o = grp:toggle\nsource = secret.conf\ninput {\n  kb_options = $o\n}\n' | conf; echo x | conf secret.conf; chmod 000 "$home/.config/hypr/secret.conf"
    run "${LIVE[@]}"; one_missing; says "No line"; says "hyprctl getoption input:kb_options"; says "hyprland.conf"; says_not Lua
    while IFS='|' read -r change line; do
        ready; new_session running; use_version 0.55.2; printf '# a comment\n%s\n' "$line" | conf
        for options in session files; do
            if [[ $options == session ]]; then run "${LIVE[@]}"; else run "$QUICK"; fi
            exits 0
            if [[ $change == harmful ]]; then says "still missing"; says "hyprland.conf:2"; says Firefox; else says_not IM_MODULE; says_not "still missing"; fi
        done
        [[ ${#problems[@]} -eq 0 ]] || problem "in the case: $line"
    done <<'EOF'
harmful|env = GTK_IM_MODULE,fcitx
harmful|envd = GTK_IM_MODULE, xim # old
harmless|env = GTK_IM_MODULE,wayland
harmless|# env = GTK_IM_MODULE,fcitx
harmless|env = MY_GTK_IM_MODULE,fcitx
harmless|env = GTK_IM_MODULE,
EOF
    check "Harmful lines of hyprland conf are named"

    ready; new_session running; use_version 0.53.3
    conf <<'EOF'
exec-once = waybar
exec-once = fcitx5 -d
exec = uwsm app -- punto
# exec-once = punto
bind = SUPER, P, exec, punto
exec-once = pkill -x punto
exec-once = fcitx5-remote -o
EOF
    run "${LIVE[@]}"; all_ready; says "no longer needed"; says "hyprland.conf:2"; says "hyprland.conf:3"
    for line in 1 4 5 6 7; do says_not "hyprland.conf:$line"; done
    check "Start lines of hyprland conf are hints"

    for version in 0.53.3 0.55.2; do
        for change in '|0|Pause' 'l|0||127' 'd|0|pause'; do
            ready; new_session running; use_version "$version"; echo '# nothing' | conf
            IFS='|' read -ra options <<<"$change"; old_bound '' 64 Q; old_bound "${options[@]}"; run "${LIVE[@]}"; one_missing; says "binding on Pause"
            [[ ${#problems[@]} -eq 0 ]] || problem "in the case: $version, $change"
        done
        ready; new_session running; use_version "$version"; echo '# nothing' | conf
        old_bound n 0 Pause; old_bound ln 0 '' 127; old_bound '' 0 Pause 0 resize; old_bound '' 64 Pause; run "${LIVE[@]}"; all_ready; says_not "binding on"
        # The command of a binding shows here; its line is only the place.
        ready; new_session running; use_version "$version"; global_keys us,ru '' ''; old_bound '' 64 F1 0 '' exec 'hyprctl switchxkblayout all next'
        printf 'bind = SUPER, F2, exec, true\nbind = SUPER, F1, exec, hyprctl switchxkblayout all next\n' | conf
        run "${LIVE[@]}"; one_missing; says "switches the layout"; says "hyprland.conf:2"; says "kb_layout = us"; says_not 'kb_layout = "'
        for ((line = 0; line < 1500; line++)); do old_bound '' 64 "x$line"; done; run "${LIVE[@]}"; one_missing; says "switches the layout"
        printf '$c = hyprctl switchxkb\nbind = SUPER, F1, exec, $clayout all next\n' | conf; run "${LIVE[@]}"; one_missing; says "hyprctl binds"
        global_keys us '' ''; run "${LIVE[@]}"; all_ready; says_not binding
    done
    check "Bindings of an older Hyprland are read"
}

# ------------------------------------------------------------------------------------------------------- the start by the path unit
# The command of the service as systemd gives it to the shell.
service_command() {
    sed -n '/^ExecStart=/,/[^\\]$/p' "/home/tester/$SERVICE" | sed 's/\\$//' | tr '\n' ' ' | sed "s|^ExecStart=/bin/sh -c '||; s/' *\$//; s/\\\$\\\$/\$/g; s/%%/%/g"
}
notice() { # the service, as it runs in the user manager; its exit code is in $code, its seconds in $took
    local begin=$SECONDS
    code=0
    as_tester PATH=/opt/notice:/usr/bin:/bin XDG_RUNTIME_DIR=/tmp/session/run timeout 60 /bin/sh -c "$(service_command)" >/tmp/out 2>&1 || code=$?
    took=$((SECONDS - begin))
    exits 0; is "$(cat /tmp/out)" ''
}
process() { # user, name: a process with this name; its number is in $pid
    rm -f /tmp/pid
    sudo -u "$1" bash -c 'printf %s "$1" >"/proc/$$/comm"; echo $$ >/tmp/pid; sleep 900 & wait' - "$2" >/dev/null 2>&1 &
    while [[ ! -s /tmp/pid ]]; do sleep 0.02; done
    pid=$(cat /tmp/pid); sleep 0.05
}
folder() { # name, process or nothing: a folder of Hyprland, with its lock file
    mkdir -p "/tmp/session/run/hypr/$1"; [[ -z ${2:-} ]] || printf '%s\nwayland-1\n' "$2" >"/tmp/session/run/hypr/$1/hyprland.lock"
    chown -R tester /tmp/session/run
}
new_notice() { pkill -x Hyprland || true; new_session stopped; rm -rf /tmp/session/run/hypr/*; : >/tmp/session/log; }
manager_has() { echo "HYPRLAND_INSTANCE_SIGNATURE=$1" >/tmp/session/manager; }
started() { # the calls; before a start the user manager reads its units again, because Punto may be new
    [[ -z $1 ]] || set -- "--user daemon-reload" "$@"
    [[ $(head -n 1 /tmp/session/log) == "$1" && $(sort /tmp/session/log) == "$(printf '%s\n' "$@" | sort)" ]] || problem "asked for: $(xargs </tmp/session/log), not for: $*"
}

part_start() {
    local first file pid old took commands
    readonly START_BOTH=("--user --no-block start $FCITX_UNIT" "--user --no-block start $PUNTO_UNIT")

    # The commands of the header; Punto has an autostart file of the user here.
    ready; printf '[Desktop Entry]\nType=Application\nExec=punto\nOnlyShowIn=Hyprland;\n' | put_file "$home/.config/autostart/punto.desktop"
    echo mine | put_file "$home/$UNITS/mine.service"
    commands=$(sed -n '/^# To go back/,/^# The files that it changed/s/^#   //p' "/home/tester/$script")
    [[ -n $commands ]] || problem "no commands in the header"
    as_tester bash -c "$commands" >/tmp/out 2>&1 || true
    for file in "${START_FILES[@]}" ${START_LINK:-}; do want_not test -L "$home/$file"; want_not test -e "$home/$file"; done
    want_not test -e "$home/$FCITX_FILE"; want test -s "$home/.config/autostart/punto.desktop"; want test -s "$home/$UNITS/mine.service"
    check "Way back removes the start - the files"

    [[ $FCITX_ENTRY != yes ]] || {
        home=/home/tester; make_units
        want starts_in Hyprland "$FCITX_UNIT"; want_not starts_in KDE "$FCITX_UNIT"; want_not starts_in GNOME "$FCITX_UNIT"
        want grep -qx 'Exec=/usr/bin/fcitx5' "$home/$FCITX_FILE"
        if [[ $distro != opensuse-* ]]; then
            mkdir -p /etc/xdg/autostart; printf '[Desktop Entry]\nType=Application\nExec=/usr/bin/fcitx5\n' >"/etc/xdg/autostart/${FCITX_FILE##*/}"
            fresh; run "$QUICK"; exits 0; want_not test -e "$home/$FCITX_FILE"; rm "/etc/xdg/autostart/${FCITX_FILE##*/}"
        fi
    }
    check "Missing autostart file of Fcitx5 is made"
    [[ $START == path ]] || return 0

    # --- the files
    home=/home/tester
    as_tester XDG_RUNTIME_DIR=/tmp systemd-analyze --user verify "$home/$START_FILE" "$home/$SERVICE" >/tmp/out 2>&1 || problem "systemd refuses the units"
    is "$(cat /tmp/out)" ''
    want test "$home/$START_LINK" -ef "$home/$START_FILE"
    # Every change in the folder of Hyprland starts the service: with the usual limit of systemd the fifth login in ten seconds breaks it.
    want grep -qx 'StartLimitIntervalSec=0' "$home/$SERVICE"
    # An interrupted run: the link is missing.
    ready; rm "$home/$START_LINK"; run "$QUICK"; exits 0; says_not "Everything is set up already"; want test "$home/$START_LINK" -ef "$home/$START_FILE"; is "$(backups)" ''
    # In a session the script starts the programs itself, so the service must not do it again for this session.
    fresh; new_session running; manager_has this; run "${LIVE[@]}"; all_ready
    is "$(cat /tmp/session/run/fcitx5-setup-hyprland)" this; before "start $FCITX_UNIT" "restart fcitx5-setup-hyprland.path"
    # The unit does not run, or cannot run.
    ready; new_session running; touch /tmp/session/stopped; run "${LIVE[@]}"; all_ready; says "Everything is set up already"; want_not test -e /tmp/session/stopped
    ready; new_session running; touch /tmp/session/stopped /tmp/session/dead; run "${LIVE[@]}"; one_missing; says "systemctl --user status fcitx5-setup-hyprland.path"
    # Outside a session it starts too, for the next login.
    fresh; new_session stopped; rm /tmp/session/hyprland; run "${LIVE[@]}"; exits 0; want grep -q "start fcitx5-setup-hyprland.path" /tmp/session/log
    check "Start of Hyprland is noticed - the files"

    # --- the service
    home=/home/tester
    mkdir -p /opt/notice
    stub /opt/notice/systemctl 'case "$*" in
    *show-environment) cat /tmp/session/manager ;;
    *"show -P MainPID "*Fcitx5*) cat /tmp/session/main-fcitx5 2>/dev/null || echo 0 ;;
    *"show -P MainPID "*punto*) cat /tmp/session/main-punto 2>/dev/null || echo 0 ;;
    *) echo "$*" >>/tmp/session/log ;;
esac'
    # The new session comes late; until then there are the variables and folders of old ones.
    new_notice; process tester old; old=$pid; kill "$old"; process tester Hyprland
    folder crashed "$old"; folder ended; folder other "$$"; manager_has crashed
    (sleep 1.5; cp /tmp/session/log /tmp/early; folder new "$pid"; manager_has ended; sleep 0.5; manager_has new) &
    notice; started "${START_BOTH[@]}"; is "$(cat /tmp/early)" ''; [[ $took -le 5 ]] || problem "it took $took seconds"
    check "Leftovers of an ended session do no harm"

    # The same session again: the user has ended Punto in the meantime, and a second Hyprland runs in a window.
    : >/tmp/session/log; notice; started ''; [[ $took -le 2 ]] || problem "it took $took seconds"
    old=$pid; process tester Hyprland; folder nested "$pid"; notice; started ''; [[ $took -le 2 ]] || problem "it took $took seconds"
    check "Later changes in the session start nothing"

    # Fcitx5 of the previous session still runs, the tray program has ended already; then both belong to this session.
    new_notice; process tester fcitx5; echo "$pid" >/tmp/session/main-fcitx5; process tester Hyprland; folder new "$pid"; manager_has new
    notice; started "--user --no-block restart $FCITX_UNIT" "${START_BOTH[1]}"
    new_notice; process tester Hyprland; folder new "$pid"; manager_has new; process tester fcitx5; echo "$pid" >/tmp/session/main-fcitx5
    notice; started "${START_BOTH[@]}"
    # Hyprland has a second name, which is a link; the process has the name with which it was started.
    pkill -x fcitx5 || true; new_notice; process tester hyprland; folder new "$pid"; manager_has new; notice; started "${START_BOTH[@]}"; pkill -x hyprland || true
    check "Programs of the previous session are replaced - the service"

    new_notice; notice; started ''; [[ $took -le 2 ]] || problem "without Hyprland it took $took seconds"
    new_notice; process root Hyprland; folder new "$pid"; manager_has new; notice; started ''; [[ $took -le 2 ]] || problem "with Hyprland of another user it took $took seconds"
    # Hyprland in a window of another desktop tells the user manager nothing; the old variables name another program.
    new_notice; process tester sleeper; folder old "$pid"; manager_has old; process tester Hyprland; folder window "$pid"
    notice; started ''; [[ $took -ge 10 && $took -le 20 ]] || problem "it waited $took seconds"
    pkill -x Hyprland || true
    check "No Hyprland session comes"
}

part_own() { own_cases; }
