# Installs Fcitx5 on Fedora with Hyprland and sets it up for Punto. Tested on Fedora 45. Fedora itself has no Hyprland.

PACKAGES=(fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool)
readonly SCRIPT=fcitx5-setup-fedora-hyprland.sh
readonly HYPRLAND_FROM="Fedora itself does not have it. This script was tested with
  the packages of the Copr sdegler/hyprland. It belongs to a third party, not to Fedora or Punto; you use it at your own risk:
    sudo dnf copr enable sdegler/hyprland
    sudo dnf install hyprland"

check_system() {
    [ "$(os_field ID)" = fedora ] || die "this script is for Fedora with Hyprland, this system is $(os_field PRETTY_NAME)."
    check_hyprland
    [ "$(os_field VERSION_ID)" = 45 ] ||
        warn "this script was tested on Fedora 45, this system is Fedora $(os_field VERSION_ID)."
}

# fcitx5-autostart sets the input method variables in every session. The script never installs it. While it is there, its autostart file
# starts Fcitx5, also in other desktops, so the script makes none of its own.
has_autostart_package() { rpm -q --quiet fcitx5-autostart; }
explains_variable() { has_autostart_package; }
find_own_steps() {
    ! has_autostart_package || STEPS+=("The package fcitx5-autostart. It sets GTK_IM_MODULE in every session, and with it Punto does not work in Firefox and
     other GTK programs. Remove it:
        sudo dnf remove fcitx5-autostart
     It also starts Fcitx5, so run this script again before you log out: it then sets up that start itself. After that log out and
     log in again.")
}
