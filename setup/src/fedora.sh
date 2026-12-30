#{kde
# Installs Fcitx5 on Fedora KDE and sets it up for Punto. For KDE Plasma 6 on Wayland, tested on Fedora 45.

PACKAGES=(fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool dbus-tools)

check_system() {
    [ "$(os_field ID)" = fedora ] || die "this script is for Fedora, this system is $(os_field PRETTY_NAME)."
    [ "$(os_field VERSION_ID)" = 45 ] ||
        warn "this script was tested on Fedora 45, this system is Fedora $(os_field VERSION_ID)."
}

# fcitx5-autostart sets the input method variables in every graphical session, which moves programs off the input
# method of KWin. The script never installs it.
#}kde
install_packages() {
    sudo dnf install -y "${PACKAGES[@]}" || die "the packages were not installed."
}

#{kde
extra_warnings() {
    ! rpm -q --quiet fcitx5-autostart ||
        warn "the package fcitx5-autostart is installed. It sets GTK_IM_MODULE and QT_IM_MODULE in every session, and Punto may
  not work in some programs. Remove it: sudo dnf remove fcitx5-autostart"
}
#}kde
