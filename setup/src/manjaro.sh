#{kde
# Installs Fcitx5 on Manjaro KDE and sets it up for Punto. For KDE Plasma 6 on Wayland.

PACKAGES=(fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool)

check_system() {
    [ "$(os_field ID)" = manjaro ] || die "this script is for Manjaro, this system is $(os_field PRETTY_NAME)."
}

#}kde
install_packages() {
    sudo pacman -S --needed --noconfirm "${PACKAGES[@]}" ||
        die "the packages were not installed. Update the system with \"sudo pacman -Syu\", then start this script again."
}
