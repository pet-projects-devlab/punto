#{kde
# Installs Fcitx5 on Ubuntu 26.04 with KDE Plasma (Kubuntu) and sets it up for Punto. For KDE Plasma 6 on Wayland and X11.

PACKAGES=(fcitx5 fcitx5-frontend-qt6 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-config-qt im-config dbus-bin)

check_system() {
    [ "$(os_field ID) $(os_field VERSION_ID)" = "ubuntu 26.04" ] ||
        die "this script is for Ubuntu 26.04, this system is $(os_field PRETTY_NAME)."
}

#}kde
install_packages() {
    sudo apt-get update || warn "the package lists were not updated completely."
    sudo apt-get install -y "${PACKAGES[@]}" || die "the packages were not installed."
}

#{kde
# In the X11 session im-config starts Fcitx5 and sets the variables; in a Wayland session it does nothing.
# Every call of im-config writes a new date into the file, so it is called only when the choice differs.
extra_differs() { ! grep -qsx 'run_im fcitx5' "$HOME/.xinputrc"; }

extra_setup() {
    extra_differs || return 0
    backup "$HOME/.xinputrc"
    # im-config does not replace a file that was written by hand; that one is in the backup now.
    rm -f "$HOME/.xinputrc"
    im-config -n fcitx5 || true
    # It also cannot work in a home folder with a space in its path.
    ! extra_differs || echo 'run_im fcitx5' >"$HOME/.xinputrc"
}
#}kde
