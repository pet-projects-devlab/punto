# Fedora: what differs for the scenarios in hyprland.sh.
SYSTEM="Fedora" LIST="fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool" START=path FCITX_ENTRY=yes
FROM="Copr"

other_systems() {
    os_release 's/^ID=.*/ID=rhel/; s/^PRETTY_NAME=.*/PRETTY_NAME="Other Linux"/'; run; nothing_done; says "for $SYSTEM"; says "Other Linux"
    os_release 's/^ID=.*/ID=other\nID_LIKE=fedora/; s/^PRETTY_NAME=.*/PRETTY_NAME="Another Linux"/'; run; nothing_done; says "for $SYSTEM"; says "Another Linux"
}

own_cases() {
    local file=/etc/xdg/autostart/org.fcitx.Fcitx5.desktop change
    fresh; run "$QUICK"; exits 0; says_not "tested on Fedora"
    os_release 's/^VERSION_ID=.*/VERSION_ID=44/'; fresh; run "$QUICK"; exits 0; says "tested on Fedora 45"; says "Fedora 44"
    want test -s "$home/$START_FILE"; os_release ''
    check "Another Fedora release gets a warning on Hyprland"

    # The package with its file for the variables and its autostart file, and then without them, in the same session.
    want_not rpm -q fcitx5-autostart
    mkdir -p /etc/xdg/autostart; printf '[Desktop Entry]\nType=Application\nName=Fcitx 5\nExec=/usr/bin/fcitx5\n' >"$file"
    for change in session quick; do
        stub "/opt/$change/rpm" 'case "$*" in *fcitx5-autostart*) exit 0 ;; esac; exec /usr/bin/rpm "$@"'
        stub "/opt/$change/sudo" 'echo "sudo $*" >>/tmp/sudo-calls'; rm -f /tmp/sudo-calls; touch /tmp/sudo-calls; chmod 666 /tmp/sudo-calls
        fresh; new_session running
        if [[ $change == session ]]; then run "${LIVE[@]}" GTK_IM_MODULE=fcitx; one_missing; says "1 step"; else run "$QUICK"; exits 0; says "1 step"; fi
        says "sudo dnf remove fcitx5-autostart"; says "run this script again before"; says_not "None of the files"
        want_not test -e "$home/$FCITX_FILE"; want_not grep -qE 'remove|erase' /tmp/sudo-calls
        rm "/opt/$change/rpm"
    done
    rm "$file"; new_session running
    run "${LIVE[@]}" GTK_IM_MODULE=fcitx; one_missing; says "only the new login is left"; says_not "dnf remove"; want test -s "$home/$FCITX_FILE"
    run "${LIVE[@]}"; all_ready
    check "Fedora autostart package is a missing step on Hyprland"
}
