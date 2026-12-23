# What it does:
#   - Fcitx5 enabled as the KWin input method (System Settings -> Keyboard -> Virtual Keyboard);
#   - KDE keyboard layouts: English (US) only;
#   - one Fcitx5 group with keyboard-us (first) and keyboard-ru;
#   - hotkeys Control+Space and Super+Space, group switching keys cleared;
#   - one layout shared by all windows;
#   - no input method popup near the input field;
#   - a popup in the screen centre on layout switch (like Plasma without Fcitx5);
#   - US/RU flags in the tray instead of "en"/"ru".
#
# Run as your normal user inside the Plasma session (not as root, not with sudo):
#   bash fcitx5-setup-manjaro.sh
# sudo is asked for only to install the packages.
# Changed files are backed up to ~/.config/fcitx5-setup-backup-<date>/ first.
# Safe to run again.


main() {
set -euo pipefail

if [ "$(id -u)" -eq 0 ]; then
  echo "Run this script as your normal user, not as root." >&2
  exit 1
fi
if [ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ]; then
  export DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/$(id -u)/bus"
fi

CFG="${XDG_CONFIG_HOME:-$HOME/.config}"
DATA="${XDG_DATA_HOME:-$HOME/.local/share}"
BACKUP="$CFG/fcitx5-setup-backup-$(date +%Y%m%d-%H%M%S)"
STD_DESKTOP=/usr/share/applications/org.fcitx.Fcitx5.desktop

step() { printf '\n==> %s\n' "$*"; }
backup() {
  local f
  for f in "$@"; do
    if [ -e "$f" ]; then
      mkdir -p "$BACKUP$(dirname "${f#"$HOME"}")"
      cp -a "$f" "$BACKUP${f#"$HOME"}"
    fi
  done
}

# ---------------------------------------------------------------- 1. packages
step "1/8 Installing packages"
install_packages

# ------------------------------------------------- 2. stop Fcitx5 for editing
# Fcitx5 writes its profile on exit, so it must not run while its files change.
# KWin starts and stops Fcitx5 itself: clearing its input method stops Fcitx5.
step "2/8 Stopping Fcitx5"
CURRENT_IM="$(kreadconfig6 --file kwinrc --group Wayland --key InputMethod || true)"
case "$CURRENT_IM" in
  *fcitx*|*Fcitx*) TARGET_IM="$CURRENT_IM" ;;   # keep an existing Fcitx5 entry (e.g. a test wrapper)
  *)               TARGET_IM="$STD_DESKTOP" ;;
esac
backup "$CFG/kwinrc"
# The popup service (step 7) talks to Fcitx5; keep it stopped while Fcitx5 is down.
systemctl --user stop fcitx5-layout-osd.service 2>/dev/null || true
kwriteconfig6 --notify --file kwinrc --group Wayland --key InputMethod ""
for _ in $(seq 1 20); do pgrep -x fcitx5 >/dev/null || break; sleep 0.5; done
if pgrep -x fcitx5 >/dev/null; then
  pkill -x fcitx5 || true
  sleep 1
fi

# ----------------------------------------------------- 3. KDE layouts: us only
step "3/8 KDE keyboard layouts: English (US) only"
backup "$CFG/kxkbrc"
kwriteconfig6 --file kxkbrc --group Layout --key Use true
kwriteconfig6 --file kxkbrc --group Layout --key LayoutList us
kwriteconfig6 --file kxkbrc --group Layout --key VariantList ""
kwriteconfig6 --file kxkbrc --group Layout --key DisplayNames ""
dbus-send --session --type=signal /Layouts org.kde.keyboard.reloadConfig 2>/dev/null || true

# --------------------------------------------- 4. Fcitx5 profile: one group
step "4/8 Fcitx5: keyboard-us and keyboard-ru in one group"
mkdir -p "$CFG/fcitx5"
backup "$CFG/fcitx5/profile"
cat > "$CFG/fcitx5/profile" <<'EOF'
[Groups/0]
# Group Name
Name="Группа 1"
# Layout
Default Layout=us
# Default Input Method
DefaultIM=keyboard-ru

[Groups/0/Items/0]
# Name
Name=keyboard-us
# Layout
Layout=

[Groups/0/Items/1]
# Name
Name=keyboard-ru
# Layout
Layout=

[GroupOrder]
0="Группа 1"
EOF

# ------------------------------- 5. Fcitx5 hotkeys and no popup near the field
step "5/8 Fcitx5: hotkeys, one layout for all windows, no popup at the cursor"
backup "$CFG/fcitx5/config"
cat > "$CFG/fcitx5/config" <<'EOF'
[Hotkey]
# Trigger keys also switch between the input methods of the group
EnumerateWithTriggerKeys=True

[Hotkey/TriggerKeys]
0=Control+space

[Hotkey/EnumerateForwardKeys]
0=Super+space

[Hotkey/EnumerateGroupForwardKeys]

[Hotkey/EnumerateGroupBackwardKeys]

[Behavior]
ShowInputMethodInformation=False
showInputMethodInformationWhenFocusIn=False
# One layout for all windows
ShareInputState=All
EOF

# ----------------------------------------------------------- 6. tray flags
step "6/8 Flags in the tray"
ICONS="$DATA/icons/hicolor/scalable/apps"
IMDIR="$DATA/fcitx5/inputmethod"
mkdir -p "$ICONS" "$IMDIR"
backup "$ICONS/punto-flag-ru.svg" "$ICONS/punto-flag-us.svg" "$IMDIR/keyboard-us.conf" "$IMDIR/keyboard-ru.conf"

cat > "$ICONS/punto-flag-ru.svg" <<'EOF'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <clipPath id="c"><rect x="1" y="5" width="22" height="14" rx="1.5"/></clipPath>
  <g clip-path="url(#c)">
    <rect x="1" y="5" width="22" height="4.67" fill="#ffffff"/>
    <rect x="1" y="9.67" width="22" height="4.67" fill="#0039a6"/>
    <rect x="1" y="14.33" width="22" height="4.67" fill="#d52b1e"/>
  </g>
  <rect x="1.25" y="5.25" width="21.5" height="13.5" rx="1.4" fill="none" stroke="#000" stroke-opacity="0.35" stroke-width="0.5"/>
</svg>
EOF

cat > "$ICONS/punto-flag-us.svg" <<'EOF'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <clipPath id="c"><rect x="1" y="5" width="22" height="14" rx="1.5"/></clipPath>
  <g clip-path="url(#c)">
    <rect x="1" y="5" width="22" height="14" fill="#ffffff"/>
    <rect x="1" y="5.000" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="7.154" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="9.308" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="11.462" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="13.615" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="15.769" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="17.923" width="22" height="1.077" fill="#b22234"/>
    <rect x="1" y="5" width="9.6" height="7.54" fill="#3c3b6e"/>
    <g fill="#ffffff">
      <circle cx="2.2" cy="6.1" r="0.45"/><circle cx="4.6" cy="6.1" r="0.45"/><circle cx="7.0" cy="6.1" r="0.45"/><circle cx="9.4" cy="6.1" r="0.45"/>
      <circle cx="2.2" cy="7.9" r="0.45"/><circle cx="4.6" cy="7.9" r="0.45"/><circle cx="7.0" cy="7.9" r="0.45"/><circle cx="9.4" cy="7.9" r="0.45"/>
      <circle cx="2.2" cy="9.7" r="0.45"/><circle cx="4.6" cy="9.7" r="0.45"/><circle cx="7.0" cy="9.7" r="0.45"/><circle cx="9.4" cy="9.7" r="0.45"/>
      <circle cx="2.2" cy="11.5" r="0.45"/><circle cx="4.6" cy="11.5" r="0.45"/><circle cx="7.0" cy="11.5" r="0.45"/><circle cx="9.4" cy="11.5" r="0.45"/>
    </g>
  </g>
  <rect x="1.25" y="5.25" width="21.5" height="13.5" rx="1.4" fill="none" stroke="#000" stroke-opacity="0.35" stroke-width="0.5"/>
</svg>
EOF

cat > "$IMDIR/keyboard-us.conf" <<'EOF'
[InputMethod]
Name=English (US)
Name[ru]=Английская (США)
Icon=punto-flag-us
Label=en
LangCode=en
Addon=keyboard
Configurable=True
EOF

cat > "$IMDIR/keyboard-ru.conf" <<'EOF'
[InputMethod]
Name=Russian
Name[ru]=Русская
Icon=punto-flag-ru
Label=ru
LangCode=ru
Addon=keyboard
Configurable=True
EOF

gtk-update-icon-cache -f -t "$DATA/icons/hicolor" >/dev/null 2>&1 || true

# ------------------------------- 7. popup in the screen centre on layout switch
# Plasma shows its layout popup only when KDE itself switches the layout. With Fcitx5 the KDE
# layout never changes, so a small user service watches Fcitx5 and asks Plasma for the same popup.
step "7/8 Popup in the screen centre on layout switch"
BIN="$HOME/.local/bin"
UNITS="$CFG/systemd/user"
mkdir -p "$BIN" "$UNITS"
backup "$BIN/fcitx5-layout-osd" "$UNITS/fcitx5-layout-osd.service"

cat > "$BIN/fcitx5-layout-osd" <<'EOF'
#!/usr/bin/env bash
# Shows the Plasma layout popup in the screen centre when Fcitx5 switches the keyboard layout,
# like Plasma does on its own layout switch. Started by fcitx5-layout-osd.service.

# --auto-start=no: never let D-Bus start Fcitx5 by itself. Only KWin may start it,
# otherwise Fcitx5 runs without the Wayland input method connection and typing breaks.
fcitx() {
  busctl --user --auto-start=no --json=short call org.fcitx.Fcitx5 /controller \
    org.fcitx.Fcitx.Controller1 "$1" 2>/dev/null
}
current() { fcitx CurrentInputMethod | sed -n 's/^{"type":"s","data":\["\(.*\)"\]}$/\1/p'; }
label() {
  fcitx AvailableInputMethods | grep -o "\[\"$1\",\"[^\"]*\"" | head -n 1 |
    sed 's/^\["[^"]*","//; s/"$//'
}
show() {
  gdbus call --session --dest org.kde.plasmashell --object-path /org/kde/osdService \
    --method org.kde.osdService.kbdLayoutChanged "$1" >/dev/null 2>&1
}

last="$(current)"
# The Fcitx5 tray icon emits NewIcon on every layout switch.
dbus-monitor --session \
  "type='signal',interface='org.kde.StatusNotifierItem',member='NewIcon'" 2>/dev/null |
while read -r line; do
  case "$line" in *member=NewIcon*) ;; *) continue ;; esac
  im="$(current)"
  [ -n "$im" ] || continue                      # no focused input field
  if [ -z "$last" ]; then last="$im"; continue; fi
  [ "$im" != "$last" ] || continue              # icon changed, layout did not
  last="$im"
  name="$(label "$im")"
  show "${name:-$im}"
done
EOF
chmod +x "$BIN/fcitx5-layout-osd"

cat > "$UNITS/fcitx5-layout-osd.service" <<'EOF'
[Unit]
Description=Plasma popup on Fcitx5 keyboard layout switch
PartOf=graphical-session.target
After=graphical-session.target

[Service]
ExecStart=%h/.local/bin/fcitx5-layout-osd
Restart=always
RestartSec=3

[Install]
WantedBy=graphical-session.target
EOF

systemctl --user daemon-reload
systemctl --user enable fcitx5-layout-osd.service >/dev/null 2>&1   # started after Fcitx5, in step 8

# ------------------------------------------- 8. start Fcitx5 through KWin
step "8/8 Starting Fcitx5 (KWin input method: $TARGET_IM)"
kwriteconfig6 --notify --file kwinrc --group Wayland --key InputMethod "$TARGET_IM"
for _ in $(seq 1 20); do pgrep -x fcitx5 >/dev/null && break; sleep 0.5; done
systemctl --user restart fcitx5-layout-osd.service 2>/dev/null || echo "  (the popup service starts at the next login)"

echo
if pgrep -x fcitx5 >/dev/null; then
  echo "Done. Fcitx5 is running."
else
  echo "Done, but Fcitx5 is not running yet: log out and log in again."
fi
[ -d "$BACKUP" ] && echo "Previous files are saved in: $BACKUP"
echo "Check: click into a text field (e.g. Kate) and press Super+Space -"
echo "the layout and the flag in the tray change, the layout name pops up in the screen centre,"
echo "nothing pops up at the cursor."
}
