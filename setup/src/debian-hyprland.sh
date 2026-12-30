# Installs Fcitx5 on Debian 13 with Hyprland and sets it up for Punto. Hyprland is in the backports of Debian 13.
#
# When im-config is installed, it sets input method variables in every session, and Punto does not work in some programs then. The script
# puts a line at the beginning of ~/.xinputrc that turns im-config off in Hyprland only; other desktops stay as they are. A session that
# has the variables already needs a new login; the script says so at its end.
# To take the line away again:
#   sed -i "/fcitx5-setup-debian-hyprland/d" ~/.xinputrc
#   [ -s ~/.xinputrc ] || rm ~/.xinputrc

PACKAGES=(fcitx5 fcitx5-frontend-qt6 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-config-qt)
readonly SCRIPT=fcitx5-setup-debian-hyprland.sh
readonly HYPRLAND_FROM="It is in the backports of Debian 13:
  add the line \"deb http://deb.debian.org/debian trixie-backports main\" to a file in /etc/apt/sources.list.d, then
    sudo apt update
    sudo apt install -t trixie-backports hyprland"

check_system() {
    [ "$(os_field ID) $(os_field VERSION_ID)" = "debian 13" ] ||
        die "this script is for Debian 13 with Hyprland, this system is $(os_field PRETTY_NAME)."
    check_hyprland
    [ ! -e "$HOME/.xinputrc" ] || { [ -f "$HOME/.xinputrc" ] && [ -r "$HOME/.xinputrc" ]; } ||
        die "$HOME/.xinputrc cannot be read, so it cannot be saved. Move it away and start this script again."
}

# im-config reads this file in the session start and "return" ends only the file. It reads the one in /etc only when the user has none.
readonly OFF_IN_HYPRLAND='case ":${XDG_CURRENT_DESKTOP:-}:" in *:Hyprland:*) return 0 ;; esac    # '"$SCRIPT: no im-config in Hyprland"
readonly AS_BEFORE="[ ! -r /etc/X11/xinit/xinputrc ] || . /etc/X11/xinit/xinputrc    # $SCRIPT: the same as without this file"

# Is im-config off in Hyprland? The file of fcitx5-setup-debian.sh does that too.
im_config_off() {
    [ -e "$HOME/.xinputrc" ] || return 1
    [ "$(head -n 1 "$HOME/.xinputrc")" = "$OFF_IN_HYPRLAND" ] ||
        [ "$(grep -vE '^[[:space:]]*(#|$)' "$HOME/.xinputrc")" = '[ "$XDG_SESSION_TYPE" = wayland ] || run_im fcitx5' ]
}
own_differs() { command -v im-config >/dev/null && ! im_config_off; }
own_setup() {
    own_differs || return 0
    {
        echo "$OFF_IN_HYPRLAND"
        if [ -e "$HOME/.xinputrc" ]; then cat "$HOME/.xinputrc"; else echo "$AS_BEFORE"; fi
    } >"$STAGE/xinputrc"
    backup "$HOME/.xinputrc"
    rm -f "$HOME/.xinputrc"     # when it is a link, its target stays as it is
    cat "$STAGE/xinputrc" >"$HOME/.xinputrc"
}

# The variables of this session are from im-config when it was turned off after the login.
explains_variable() {
    command -v im-config >/dev/null && im_config_off &&
        [ "$HOME/.xinputrc" -nt "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/hypr/$HYPRLAND_INSTANCE_SIGNATURE/hyprland.lock" ] || return 1
    STEPS+=("The new login. At the last one im-config had set GTK_IM_MODULE, and with it Punto does not work in Firefox and other GTK programs.
     The script has turned that off for Hyprland: log out and log in again.")
}
