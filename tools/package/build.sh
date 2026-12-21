#!/usr/bin/env bash
# Build and check the fcitx5-punto package of a distribution in podman containers.
#
# Usage: tools/package/build.sh <ubuntu|fedora|opensuse|arch|all>
#
# Runs on a Linux host with git and podman, from a git checkout. The package is built from HEAD
# (uncommitted changes are not packaged), checked in a clean container of the same distribution and
# copied to dist/<target>/. Every check prints "PASS: <scenario>" or "FAIL: <scenario>"; any failed
# step or check makes the script exit non-zero.
set -euo pipefail

readonly TARGETS=(ubuntu fedora opensuse arch)

usage() {
    {
        echo "Usage: $(basename "$0") <target>"
        echo "Valid targets: ${TARGETS[*]} all"
    } >&2
    exit 2
}

[[ $# -eq 1 ]] || usage
case "$1" in
    ubuntu | fedora | opensuse | arch) selected=("$1") ;;
    all) selected=("${TARGETS[@]}") ;;
    *) usage ;;
esac

repo_root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
readonly repo_root

# The version comes from `project(Punto VERSION x.y.z ...)` in the root CMakeLists.txt.
version=$(sed -nE 's/^project\(Punto VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' "$repo_root/CMakeLists.txt")
[[ -n $version ]] || { echo "Cannot read the project version from CMakeLists.txt" >&2; exit 1; }
readonly version

build_target() {
    echo "Target $1: not implemented" >&2
    return 1
}

for target in "${selected[@]}"; do
    build_target "$target"
done
