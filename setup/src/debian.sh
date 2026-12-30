#{kde
# Installs Fcitx5 on Debian 13 with KDE Plasma and sets it up for Punto. For KDE Plasma 6 on Wayland and X11.
# It also writes ~/.xinputrc, so that im-config works in X11 sessions only: in a Wayland session it would set input method variables. A
# session that has them already needs a new login; the script says so at its end.

PACKAGES=(fcitx5 fcitx5-frontend-qt6 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-config-qt im-config dbus-bin)

check_system() {
    [ "$(os_field ID) $(os_field VERSION_ID)" = "debian 13" ] ||
        die "this script is for Debian 13, this system is $(os_field PRETTY_NAME)."
}

#}kde
install_packages() {
    # The Debian installer gives the first user no sudo rights when a root password was set in it.
    command -v sudo >/dev/null && sudo true || die "the packages cannot be installed with sudo: the password was wrong, or you may not use sudo.
  The second is normal when a root password was set in the Debian installer. This command gives you the rights, it asks for the root password:
    su - -c \"apt-get install -y sudo && usermod -aG sudo $(id -un)\"
  Then restart the computer (a new login alone may keep the old rights) and start this script again."
    sudo apt-get update || warn "the package lists were not updated completely."
    sudo apt-get install -y "${PACKAGES[@]}" || die "the packages were not installed."
}

#{kde
variables_set() { [ "${XDG_SESSION_TYPE:-}" = wayland ] && [ -n "${GTK_IM_MODULE:-}${QT_IM_MODULE:-}" ]; }

extra_warnings() {
    [ ! -e "$HOME/.xinputrc" ] || { [ -f "$HOME/.xinputrc" ] && [ -r "$HOME/.xinputrc" ]; } ||
        die "$HOME/.xinputrc cannot be read, so it cannot be saved. Move it away and start this script again."
    ! variables_set || warn "on Debian im-config sets such variables at login. This script turns that off for Wayland: log out and log in again
  after it. If they are still set then, they come from another place, see above."
}
extra_final() {
    ! variables_set || echo "This session still has the input method variables that are named at the start: log out and log in again."
}

# On Debian im-config also acts in a Wayland session, even without this file: it sets the input method variables and calls fcitx5.
# With this file it does so only in an X11 session; on Wayland KWin starts Fcitx5.
xinputrc() {
    cat <<'END'
# Written by fcitx5-setup-debian.sh: im-config starts Fcitx5 in an X11 session only, on Wayland KWin starts it.
[ "$XDG_SESSION_TYPE" = wayland ] || run_im fcitx5
END
}

extra_differs() { ! xinputrc | cmp -s - "$HOME/.xinputrc"; }

extra_setup() {
    extra_differs || return 0
    backup "$HOME/.xinputrc"
    rm -f "$HOME/.xinputrc"     # when it is a link, its target stays as it is
    xinputrc >"$HOME/.xinputrc"
}
#}kde
