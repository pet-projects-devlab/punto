#!/usr/bin/env bash
# Setup scripts match their sources: the committed scripts equal the generated ones, and the check names a script
# that differs, that is missing, or that has no source.
# Hyprland script has no KDE parts: the generator leaves them out of it, no script holds a marker line, and a Hyprland script
# has only the way to start that its distribution uses. A part marked "hyprland" is in every Hyprland script and in no KDE script.
set -euo pipefail

setup=$(cd "$(dirname "$0")/.." && pwd)
problem() { echo "$*" >&2; exit 1; }

bash "$setup/generate.sh" --check

for script in "$setup"/fcitx5-setup-*.sh; do
    ! grep -nE '^[[:space:]]*#[{}]' "$script" || problem "$(basename "$script") holds a marker line"
done
for source in "$setup"/src/*-hyprland.sh; do
    distro=$(basename "$source" .sh) script=$setup/fcitx5-setup-$(basename "$source")
    ! grep -niE 'kwin|kwriteconfig6|kreadconfig6|kxkbrc|plasma' "$script" || problem "$distro has parts for KDE"
    case $distro in
        arch-* | manjaro-* | opensuse-*) own=hyprland-session.target other=fcitx5-setup-hyprland.path ;;
        *) own=fcitx5-setup-hyprland.path other=hyprland-session.target ;;
    esac
    grep -qF "$own" "$script" || problem "$distro does not start with $own"
    ! grep -nF "$other" "$script" || problem "$distro has the start of the other distributions"
done

copy=$(mktemp -d)
trap 'rm -rf "$copy"' EXIT
fresh_copy() { rm -rf "$copy/setup"; cp -r "$setup" "$copy/setup"; }

refused() { # expected names
    local out name
    if out=$(bash "$copy/setup/generate.sh" --check 2>&1); then problem "the check accepted a wrong $*"; fi
    for name in "$@"; do grep -qF "$name" <<<"$out" || problem "the check does not name $name: $out"; done
}

names=()
for script in "$setup"/fcitx5-setup-*.sh; do names+=("$(basename "$script")"); done
[[ ${#names[@]} -eq 12 ]] || problem "${#names[@]} scripts instead of 12"
# One wrong script is enough; all of them at once show that each is looked at.
fresh_copy
printf ' ' >>"$copy/setup/${names[-1]}"
refused "${names[-1]}"
for script in "${names[@]}"; do printf ' ' >>"$copy/setup/$script"; done
refused "${names[@]}"
for script in "${names[@]}"; do rm "$copy/setup/$script"; done
refused "${names[@]}"
fresh_copy
touch "$copy/setup/fcitx5-setup-other.sh"
refused fcitx5-setup-other.sh

fresh_copy
printf '#{hyprland\nonly_hyprland=yes\n#}hyprland\n' >>"$copy/setup/src/common.sh"
bash "$copy/setup/generate.sh"
for script in "${names[@]}"; do
    count=$(grep -cx 'only_hyprland=yes' "$copy/setup/$script" || true)
    case $script in *-hyprland.sh) want=1 ;; *) want=0 ;; esac
    [[ $count -eq $want ]] || problem "the part for Hyprland is $count times in $script"
done

# With names only those scripts are written.
fresh_copy
printf ' ' >>"$copy/setup/fcitx5-setup-arch.sh"
printf ' ' >>"$copy/setup/fcitx5-setup-arch-hyprland.sh"
bash "$copy/setup/generate.sh" arch-hyprland
cmp "$setup/fcitx5-setup-arch-hyprland.sh" "$copy/setup/fcitx5-setup-arch-hyprland.sh"
! cmp -s "$setup/fcitx5-setup-arch.sh" "$copy/setup/fcitx5-setup-arch.sh" || problem "generate.sh NAME writes other scripts too"
! bash "$copy/setup/generate.sh" nothing 2>/dev/null || problem "generate.sh accepts a name without a source"
