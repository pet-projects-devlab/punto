# Installs Fcitx5 on openSUSE Tumbleweed with Hyprland and sets it up for Punto.

PACKAGES=(fcitx5 fcitx5-qt6 fcitx5-gtk3 fcitx5-gtk4 fcitx5-configtool)
readonly SCRIPT=fcitx5-setup-opensuse-hyprland.sh
readonly UPDATE="sudo zypper dup"
readonly HYPRLAND_FROM="Install it with \"sudo zypper install hyprland\"."

check_system() {
    [ "$(os_field ID)" = opensuse-tumbleweed ] ||
        die "this script is for openSUSE Tumbleweed with Hyprland, this system is $(os_field PRETTY_NAME)."
    check_hyprland
}

# The autostart file of the package calls fcitx5-autostart, which starts Fcitx5 only when the variable INPUT_METHOD selects it.
input_method_selects_fcitx() {
    local value
    if "$SESSION"; then
        value=$(systemctl --user show-environment 2>/dev/null | sed -n 's/^INPUT_METHOD=//p' || true)
    else
        value=$(sed -n 's/^INPUT_METHOD="\{0,1\}\([^"]*\)"\{0,1\}[ \t]*$/\1/p' /etc/sysconfig/language 2>/dev/null | tail -n 1 || true)
    fi
    case $value in fcitx | fcitx5) true ;; *) false ;; esac
}
starts_nothing() {
    case "$(desktop_value "$1" Exec)" in *fcitx5-autostart*) ! input_method_selects_fcitx ;; *) false ;; esac
}
system_starts_fcitx() {
    local file=/etc/xdg/autostart/org.fcitx.Fcitx5.desktop
    [ -e "$file" ] && ! starts_nothing "$file"
}
