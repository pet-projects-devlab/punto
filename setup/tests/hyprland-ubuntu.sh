# Ubuntu 26.04: what differs for the scenarios in hyprland.sh.
SYSTEM="Ubuntu 26.04" LIST="fcitx5 fcitx5-frontend-qt6 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-config-qt" START=path FCITX_ENTRY=yes
FROM="apt install hyprland"

other_systems() {
    local change
    for change in 's/^ID=.*/ID=linuxmint/' 's/^ID=.*/ID=debian/' 's/^VERSION_ID=.*/VERSION_ID="24.04"/' 's/^VERSION_ID=.*/VERSION_ID="26.10"/' '/^VERSION_ID=/d'; do
        os_release "$change"; run; nothing_done; says "for $SYSTEM"; says "$(. /etc/os-release; echo "$PRETTY_NAME")"
    done
}

own_cases() {
    local first
    # im-config does nothing here in a Wayland session, so its file is the user's.
    want_not test -e /home/tester/.xinputrc
    fresh; echo 'run_im ibus' | put_file "$home/.xinputrc"; first=$(sha256sum "$home/.xinputrc")
    run "$QUICK"; exits 0; is "$(sha256sum "$home/.xinputrc")" "$first"; is "$(backups)" ''
    check "Hyprland settings are written - the file of im-config stays"
}
