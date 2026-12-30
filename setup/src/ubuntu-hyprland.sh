# Installs Fcitx5 on Ubuntu 26.04 with Hyprland and sets it up for Punto.

PACKAGES=(fcitx5 fcitx5-frontend-qt6 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-config-qt)
readonly SCRIPT=fcitx5-setup-ubuntu-hyprland.sh
readonly HYPRLAND_FROM="It is in the repository \"universe\" of Ubuntu: sudo apt install hyprland"

check_system() {
    [ "$(os_field ID) $(os_field VERSION_ID)" = "ubuntu 26.04" ] ||
        die "this script is for Ubuntu 26.04 with Hyprland, this system is $(os_field PRETTY_NAME)."
    check_hyprland
}
