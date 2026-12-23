# Installs Fcitx5 on Manjaro KDE (Plasma 6, Wayland) and sets it up for Punto.

install_packages() {
    sudo pacman -S --needed --noconfirm fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool
}
