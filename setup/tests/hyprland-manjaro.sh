# Manjaro: what differs for the scenarios in hyprland.sh.
SYSTEM="Manjaro" LIST="fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool" START=target FCITX_ENTRY=no
FROM="pacman -S hyprland" UPDATE_WITH="sudo pacman -Syu"

other_systems() {
    os_release 's/^ID=.*/ID=arch/; s/^PRETTY_NAME=.*/PRETTY_NAME="Arch Linux"/'; run; nothing_done; says "for $SYSTEM"; says "Arch Linux"
    os_release 's/^ID=.*/ID=other\nID_LIKE=manjaro/; s/^PRETTY_NAME=.*/PRETTY_NAME="Other Linux"/'; run; nothing_done; says "for $SYSTEM"; says "Other Linux"
}

own_cases() { :; }
