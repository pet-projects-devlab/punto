# Installs Fcitx5 on Arch Linux with Hyprland and sets it up for Punto.

PACKAGES=(fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool)
readonly SCRIPT=fcitx5-setup-arch-hyprland.sh
readonly UPDATE="sudo pacman -Syu"
readonly HYPRLAND_FROM="Install it with \"sudo pacman -S hyprland\"."

check_system() {
    local folder
    for folder in "$HOME/.local/share/omarchy" /usr/share/omarchy; do
        [ ! -d "$folder" ] || die "this script is for Arch Linux, this system is Omarchy, which sets up Fcitx5 in its own way."
    done
    if [ "$(os_field ID)" != arch ] || [ "$(os_field NAME)" != "Arch Linux" ]; then
        die "this script is for Arch Linux with Hyprland, this system is $(os_field NAME)."
    fi
    check_hyprland
}
