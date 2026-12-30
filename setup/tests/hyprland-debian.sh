# Debian 13: what differs for the scenarios in hyprland.sh. im-config is the real one; Fcitx5 is replaced where im-config would start it.
SYSTEM="Debian 13" LIST="fcitx5 fcitx5-frontend-qt6 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-config-qt" START=path FCITX_ENTRY=yes
FROM="trixie-backports"

other_systems() {
    local change
    for change in 's/^ID=.*/ID=ubuntu/' 's/^VERSION_ID=.*/VERSION_ID="12"/' 's/^VERSION_ID=.*/VERSION_ID="14"/' '/^VERSION_ID=/d'; do
        os_release "$change"; run; nothing_done; says "for $SYSTEM"; says "$(. /etc/os-release; echo "$PRETTY_NAME")"
    done
    # The first user of the installer may have no sudo rights.
    mkdir -p /opt/stub; stub /opt/stub/sudo 'exit 1'; os_release ''
    run PATH=/opt/stub:/usr/bin:/bin; nothing_done; says "usermod -aG sudo tester"; rm /opt/stub/sudo
    check "User without sudo rights is refused on Hyprland"
    # A file that cannot be saved.
    fresh; echo 'run_im ibus' >"$home/.xinputrc"; chmod 600 "$home/.xinputrc"; local before=$home_before; home_before=$(state "$home")
    run; nothing_done; says "$home/.xinputrc"; rm -rf "$home"; home=/home/tester home_before=$before
    check "Files of the user are saved on Hyprland - a file that cannot be saved stops the script"
}

# The variables and the start of Fcitx5 in the sessions other than Hyprland.
others() { for kind in "wayland KDE" "x11 KDE" "wayland GNOME" "x11 GNOME"; do echo "$kind: $(im_config_session $kind | xargs)"; done; }

own_cases() {
    local kind change first before file
    want command -v im-config
    mv /usr/bin/fcitx5 /root/fcitx5; stub /usr/bin/fcitx5 'echo "fcitx5 $*" >>/tmp/im-config-starts'
    for change in none ibus fcitx kde old-kde link dangling empty; do
        fresh; file=$home/.xinputrc
        case $change in
            ibus) printf '# mine\nrun_im ibus\n' | put_file "$file" ;;
            fcitx) as_tester im-config -n fcitx5 >/dev/null 2>&1; want test -s "$file" ;;
            kde) sed -n '/^# Written by fcitx5-setup-debian.sh/,/^\[/p' /root/kde-xinputrc | put_file "$file" ;;
            old-kde) printf '\n# another comment\n[ "$XDG_SESSION_TYPE" = wayland ] || run_im fcitx5\n' | put_file "$file" ;;
            link) echo 'run_im ibus' | put_file "$home/dotfiles/xinputrc"; as_tester ln -s dotfiles/xinputrc "$file" ;;
            dangling) as_tester ln -s dotfiles/nothing "$file" ;;
            empty) as_tester touch "$file" ;;
        esac
        before=$(others); cp -L "$file" /tmp/changed 2>/dev/null || rm -f /tmp/changed
        case $change in none | fcitx) [[ -n $(im_config_session wayland Hyprland) ]] || problem "nothing to remove" ;; esac
        run "$QUICK"; exits 0
        is "$(im_config_session wayland Hyprland)" ''; is "$(im_config_session wayland Hyprland:other)" ''
        is "$(others)" "$before"
        case $change in
            kde | old-kde) want cmp /tmp/changed "$file"; is "$(backups)" '' ;;
            none | dangling) want_not test -L "$file"; want_not test -e "$home/dotfiles/nothing" ;;
            *) want_not test -L "$file"; want cmp /tmp/changed "$(backups)/.xinputrc"; want cmp /tmp/changed <(sed 1d "$file") ;;
        esac
        [[ $change != link ]] || want cmp /tmp/changed "$home/dotfiles/xinputrc"
        first=$(state "$home"); run "$QUICK"; exits 0; says "Everything is set up already"; still "$home" "$first"
        # The way back.
        [[ $change == kde || $change == old-kde ]] ||
            as_tester bash -c "$(sed -n '/^# To take the line/,/^#$/s/^#   //p' "/home/tester/$script")" >/tmp/out 2>&1 || problem "the way back fails"
        case $change in none | dangling | empty) want_not test -e "$file" ;; *) want cmp /tmp/changed "$file" ;; esac
        [[ ${#problems[@]} -eq 0 ]] || problem "in the case: $change"
    done
    mv /root/fcitx5 /usr/bin/fcitx5
    check "Debian keeps other sessions as they were - with the files of im-config"

    # The session began before the run, so its programs have the variables.
    for change in variable manager; do
        fresh; new_session running; [[ $change != manager ]] || echo GTK_IM_MODULE=fcitx >/tmp/session/manager
        first=(); [[ $change != variable ]] || first=(GTK_IM_MODULE=fcitx QT_IM_MODULE=fcitx XMODIFIERS=@im=fcitx)
        for kind in first second; do
            run "${LIVE[@]}" "${first[@]}"; one_missing; says "1 step"; says im-config; says "log out and log in again"; says_not "None of the files"
        done
    done
    # A session that began after it: im-config is not the cause.
    touch -d '+1 minute' /tmp/session/run/hypr/test/hyprland.lock
    run "${LIVE[@]}" "${first[@]}"; one_missing; says "None of the files"; says_not "im-config had"
    : >/tmp/session/manager; run "${LIVE[@]}"; all_ready
    # Without im-config there is nothing to do.
    mv /usr/bin/im-config /root/; fresh; run "$QUICK"; exits 0; want_not test -e "$home/.xinputrc"; mv /root/im-config /usr/bin/
    check "Variables of the running Debian session are explained"
}
