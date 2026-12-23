#!/usr/bin/env bash
# Setup scripts match their sources: the committed scripts equal the generated ones, and the check names a script
# that differs, that is missing, or that has no source.
set -euo pipefail

setup=$(cd "$(dirname "$0")/.." && pwd)
bash "$setup/generate.sh" --check

copy=$(mktemp -d)
trap 'rm -rf "$copy"' EXIT

refused() { # expected name
    local out
    if out=$(bash "$copy/setup/generate.sh" --check 2>&1); then
        echo "the check accepted a wrong $1" >&2
        exit 1
    fi
    grep -qF "$1" <<<"$out" || { echo "the check does not name $1: $out" >&2; exit 1; }
}

for script in "$setup"/fcitx5-setup-*.sh; do
    name=$(basename "$script")
    rm -rf "$copy/setup"
    cp -r "$setup" "$copy/setup"
    printf ' ' >>"$copy/setup/$name"
    refused "$name"
    rm "$copy/setup/$name"
    refused "$name"
done

rm -rf "$copy/setup"
cp -r "$setup" "$copy/setup"
touch "$copy/setup/fcitx5-setup-other.sh"
refused fcitx5-setup-other.sh
