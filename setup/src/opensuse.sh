#{kde
# Installs Fcitx5 on openSUSE Tumbleweed with KDE Plasma and sets it up for Punto. For KDE Plasma 6 on Wayland.

PACKAGES=(fcitx5 fcitx5-qt6 fcitx5-gtk3 fcitx5-gtk4 fcitx5-configtool dbus-1-tools)

check_system() {
    [ "$(os_field ID)" = opensuse-tumbleweed ] ||
        die "this script is for openSUSE Tumbleweed, this system is $(os_field PRETTY_NAME)."
}

#}kde
install_packages() {
    # zypper also exits non-zero after a successful installation, for example when another repository was skipped.
    sudo zypper --non-interactive install "${PACKAGES[@]}" || rpm -q "${PACKAGES[@]}" >/dev/null || die "the packages were not installed."
}
