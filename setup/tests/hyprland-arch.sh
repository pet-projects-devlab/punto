# Arch Linux: what differs for the scenarios in hyprland.sh.
SYSTEM="Arch Linux" LIST="fcitx5 fcitx5-qt fcitx5-gtk fcitx5-configtool" START=target FCITX_ENTRY=no
FROM="pacman -S hyprland" UPDATE_WITH="sudo pacman -Syu"

other_systems() {
    local first
    os_release 's/^ID=.*/ID=fedora/; s/^NAME=.*/NAME="Fedora Linux"/'; run; nothing_done; says "$SYSTEM"; says "Fedora Linux"
    os_release 's/^ID=.*/ID=endeavouros\nID_LIKE=arch/; s/^NAME=.*/NAME="EndeavourOS"/'; run; nothing_done; says "for $SYSTEM"; says EndeavourOS
    os_release 's/^NAME=.*/NAME="Other Arch"/'; run; nothing_done; says "for $SYSTEM"; says "Other Arch"
    os_release ''
    mkdir /usr/share/omarchy; run; rmdir /usr/share/omarchy; nothing_done; says "for $SYSTEM"; says Omarchy
    fresh; as_tester mkdir -p "$home/.local/share/omarchy"; first=$home_before; home_before=$(state "$home")
    run; nothing_done; says "for $SYSTEM"; says Omarchy
    rm -rf "$home"; home=/home/tester home_before=$first
}

own_cases() { :; }
