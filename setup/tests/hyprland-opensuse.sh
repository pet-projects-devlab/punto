# openSUSE Tumbleweed: what differs for the scenarios in hyprland.sh. The autostart file of the package calls /usr/bin/fcitx5-autostart, which
# starts Fcitx5 only when INPUT_METHOD selects it.
SYSTEM="openSUSE Tumbleweed" LIST="fcitx5 fcitx5-qt6 fcitx5-gtk3 fcitx5-gtk4 fcitx5-configtool" START=target FCITX_ENTRY=yes
FROM="zypper install hyprland" UPDATE_WITH="sudo zypper dup"

other_systems() {
    local id
    for id in opensuse-leap opensuse-slowroll fedora; do
        os_release "s/^ID=.*/ID=\"$id\"/; s/^PRETTY_NAME=.*/PRETTY_NAME=\"The $id\"/"; run; nothing_done; says "for $SYSTEM"; says "The $id"
    done
}

own_cases() {
    local value kind first
    want grep -q '^Exec=/usr/bin/fcitx5-autostart' "/etc/xdg/autostart/${FCITX_FILE##*/}"
    # the value, where it is set, what the script has to do
    while IFS='|' read -r value kind first; do
        fresh; new_session running; rm -f /etc/sysconfig/language
        case $kind in
            manager) echo "INPUT_METHOD=$value" >/tmp/session/manager; run "${LIVE[@]}" ;;
            file) printf '# INPUT_METHOD="fcitx5"\nINPUT_METHOD="%s"\n' "$value" >/etc/sysconfig/language; run "$QUICK" ;;
            stale) echo "INPUT_METHOD=\"$value\"" >/etc/sysconfig/language; run "${LIVE[@]}" ;;    # the session does not have it
        esac
        exits 0; make_units; want starts_in Hyprland "$FCITX_UNIT"
        if [[ $first == ours ]]; then
            want grep -qx 'Exec=/usr/bin/fcitx5' "$home/$FCITX_FILE"; want_not starts_in KDE "$FCITX_UNIT"
        else
            want_not test -e "$home/$FCITX_FILE"; want starts_in KDE "$FCITX_UNIT"
        fi
        # A copy of the user that calls the same program.
        fresh; new_session running
        cp "/etc/xdg/autostart/${FCITX_FILE##*/}" /tmp/copy; put_file "$home/$FCITX_FILE" </tmp/copy
        case $kind in manager) echo "INPUT_METHOD=$value" >/tmp/session/manager; run "${LIVE[@]}" ;; file) run "$QUICK" ;; stale) run "${LIVE[@]}" ;; esac
        exits 0
        if [[ $first == ours ]]; then
            want grep -qx 'Exec=/usr/bin/fcitx5' "$home/$FCITX_FILE"; want cmp /tmp/copy "$(backups)/$FCITX_FILE"
        else want cmp /tmp/copy "$home/$FCITX_FILE"; fi
        [[ ${#problems[@]} -eq 0 ]] || problem "in the case: $value, $kind"
    done <<'END'
fcitx|manager|theirs
fcitx5|manager|theirs
ibus|manager|ours
|manager|ours
fcitx5|file|theirs
fcitx|file|theirs
ibus|file|ours
|file|ours
fcitx5|stale|ours
END
    rm -f /etc/sysconfig/language
    check "Autostart of openSUSE works in Hyprland - the files"
}
