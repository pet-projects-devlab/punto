# Installs Fcitx5 on Manjaro with Hyprland and sets it up for Punto.

PACKAGES=(fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool)
readonly SCRIPT=fcitx5-setup-manjaro-hyprland.sh
readonly UPDATE="sudo pacman -Syu"
readonly HYPRLAND_FROM="Install it with \"sudo pacman -S hyprland\"."

check_system() {
    [ "$(os_field ID)" = manjaro ] || die "this script is for Manjaro with Hyprland, this system is $(os_field PRETTY_NAME)."
    check_hyprland
}
