# Installs Fcitx5 on Debian 13 with KDE Plasma and sets it up for Punto. For KDE Plasma 6 on Wayland and X11.

PACKAGES=(fcitx5 fcitx5-frontend-qt6 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-config-qt im-config dbus-bin)

check_system() {
    [ "$(os_field ID) $(os_field VERSION_ID)" = "debian 13" ] ||
        die "this script is for Debian 13, this system is $(os_field PRETTY_NAME)."
}

install_packages() {
    sudo apt-get update || warn "the package lists were not updated completely."
    sudo apt-get install -y "${PACKAGES[@]}" || die "the packages were not installed."
}
