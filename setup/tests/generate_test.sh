#!/usr/bin/env bash
# Setup scripts match their sources: the committed scripts equal the generated ones, and the check names a script
# that differs, that is missing, or that has no source.
# Hyprland script has no KDE parts: the generator leaves them out of it, no script holds a marker line, and a Hyprland script
# has only the way to start that its distribution uses.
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

refused() { # expected name
    local out
    if out=$(bash "$copy/setup/generate.sh" --check 2>&1); then problem "the check accepted a wrong $1"; fi
    grep -qF "$1" <<<"$out" || problem "the check does not name $1: $out"
}

fresh_copy
for script in "$setup"/fcitx5-setup-*.sh; do
    name=$(basename "$script")
    printf ' ' >>"$copy/setup/$name"
    refused "$name"
    rm "$copy/setup/$name"
    refused "$name"
    cp "$script" "$copy/setup/$name"
done
touch "$copy/setup/fcitx5-setup-other.sh"
refused fcitx5-setup-other.sh

# With names only those scripts are written.
fresh_copy
printf ' ' >>"$copy/setup/fcitx5-setup-arch.sh"
printf ' ' >>"$copy/setup/fcitx5-setup-arch-hyprland.sh"
bash "$copy/setup/generate.sh" arch-hyprland
cmp "$setup/fcitx5-setup-arch-hyprland.sh" "$copy/setup/fcitx5-setup-arch-hyprland.sh"
! cmp -s "$setup/fcitx5-setup-arch.sh" "$copy/setup/fcitx5-setup-arch.sh" || problem "generate.sh NAME writes other scripts too"
! bash "$copy/setup/generate.sh" nothing 2>/dev/null || problem "generate.sh accepts a name without a source"
