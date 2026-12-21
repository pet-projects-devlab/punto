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
readonly PKGNAME=fcitx5-punto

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

# The version comes from `project(Punto VERSION x.y.z ...)` in the root CMakeLists.txt of HEAD.
version=$(git -C "$repo_root" show HEAD:CMakeLists.txt |
    sed -nE 's/^project\(Punto VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/p')
[[ -n $version ]] || { echo "Cannot read the project version from CMakeLists.txt" >&2; exit 1; }
readonly version

pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; }

# Checks shared by the rpm targets, run in the build container after rpmbuild: the spec's %changelog
# must name the project version, like debian/changelog for the ubuntu target.
readonly RPM_CHANGELOG_CHECK='
                changelog=$(rpm -qp --changelog /work/out/*.rpm | head -1)
                if [[ $changelog != *" - $V-1" ]]; then
                    echo "The spec %changelog has \"$changelog\", the project version is $V-1" >&2
                    exit 1
                fi'

# ---------------------------------------------------------------------------------------------
# Per-target settings.
#   image         container image of the distribution
#   build_script  runs as root in the build container: /work holds the tarball, the package file
#                 goes to /work/out; V is the version, SRC the unpacked source tree
#   pkg_glob      package file name pattern in /work/out
#   prepare       refreshes the package database in the check container
#   install_pkg   installs the package file "$PKG"
#   remove_pkg    removes the package
#   is_installed  succeeds when the package named "$1" is installed
#   list_files    lists the files of the installed package
#   pkg_version   prints "<version> <release>" of the installed package
#   license_path  where the package installs the license text
# ---------------------------------------------------------------------------------------------
configure_target() {
    case "$1" in
        arch)
            image=docker.io/manjarolinux/base:latest
            pkg_glob="$PKGNAME-$version-*-x86_64.pkg.tar.zst"
            license_path=/usr/share/licenses/$PKGNAME/LICENSE
            build_script='
                pacman -Syu --noconfirm --needed base-devel sudo
                id -u builder > /dev/null 2>&1 || useradd -m builder
                echo "builder ALL=(ALL) NOPASSWD: ALL" > /etc/sudoers.d/builder
                install -d -o builder /build
                cp "$SRC"/packaging/arch/* /work/'"$PKGNAME"'-$V.tar.gz /build/
                sed -i "s/^pkgver=.*/pkgver=$V/" /build/PKGBUILD
                chown -R builder /build
                su builder -c "cd /build && makepkg --syncdeps --noconfirm"
                cp /build/*.pkg.tar.zst /work/out/'
            prepare='pacman -Syu --noconfirm'
            install_pkg='pacman -U --noconfirm "$PKG"'
            remove_pkg='pacman -R --noconfirm '"$PKGNAME"
            is_installed='pacman -Q "$1"'
            list_files='pacman -Qlq '"$PKGNAME"
            pkg_version='pacman -Q '"$PKGNAME"' | awk "{print \$2}" | sed -E "s/^(.*)-([^-]*)$/\1 \2/"'
            ;;
        ubuntu)
            image=docker.io/library/ubuntu:24.04
            pkg_glob="${PKGNAME}_$version-*_amd64.deb"
            license_path=/usr/share/doc/$PKGNAME/copyright
            build_script='
                export DEBIAN_FRONTEND=noninteractive
                apt-get update
                apt-get install -y --no-install-recommends build-essential dpkg-dev
                cd "$SRC"
                cp -r packaging/debian debian
                changelog_version=$(dpkg-parsechangelog -S Version)
                if [[ $changelog_version != "$V-1" ]]; then
                    echo "debian/changelog has $changelog_version, the project version is $V-1" >&2
                    exit 1
                fi
                apt-get build-dep -y ./
                dpkg-buildpackage -us -uc -b
                cp ../'"$PKGNAME"'_*_amd64.deb /work/out/'
            prepare='apt-get update'
            install_pkg='DEBIAN_FRONTEND=noninteractive apt-get install -y "$PKG"'
            remove_pkg='DEBIAN_FRONTEND=noninteractive apt-get remove -y '"$PKGNAME"
            is_installed='dpkg-query -W -f="\${Status}" "$1" 2> /dev/null | grep -q "install ok installed"'
            list_files='dpkg-query -L '"$PKGNAME"
            pkg_version='dpkg-query -W -f="\${Version}" '"$PKGNAME"' | sed -E "s/^(.*)-([^-]*)$/\1 \2/"'
            ;;
        fedora)
            # The current stable Fedora release when this target was written.
            image=registry.fedoraproject.org/fedora:45
            pkg_glob="$PKGNAME-$version-*.x86_64.rpm"
            license_path=/usr/share/licenses/$PKGNAME/LICENSE
            # Cisco's openh264 repository is a third-party server (it answered 403 on 2026-12-21);
            # Fedora's own noopenh264 satisfies the same dependency.
            local dnf='dnf -y --disablerepo=fedora-cisco-openh264'
            build_script='
                '"$dnf"' install rpm-build
                spec="$SRC/packaging/rpm/'"$PKGNAME"'.spec"
                deps_txt=$(rpmspec -q --buildrequires --define "punto_version $V" "$spec")
                mapfile -t deps <<< "$deps_txt"
                '"$dnf"' install "${deps[@]}"
                mkdir -p ~/rpmbuild/SOURCES
                cp /work/'"$PKGNAME"'-$V.tar.gz ~/rpmbuild/SOURCES/
                rpmbuild -bb --define "punto_version $V" "$spec"
                cp ~/rpmbuild/RPMS/x86_64/'"$PKGNAME"'-$V-*.x86_64.rpm /work/out/'"$RPM_CHANGELOG_CHECK"
            prepare="$dnf makecache"
            install_pkg="$dnf"' install "$PKG"'
            remove_pkg="$dnf remove $PKGNAME"
            is_installed='rpm -q "$1"'
            list_files='rpm -ql '"$PKGNAME"
            pkg_version='rpm -q --qf "%{VERSION} %{RELEASE}\n" '"$PKGNAME"
            ;;
        opensuse)
            image=registry.opensuse.org/opensuse/tumbleweed:latest
            pkg_glob="$PKGNAME-$version-*.x86_64.rpm"
            license_path=/usr/share/licenses/$PKGNAME/LICENSE
            local zypper='zypper --non-interactive'
            build_script='
                '"$zypper"' refresh
                '"$zypper"' install --no-recommends rpm-build
                spec="$SRC/packaging/rpm/'"$PKGNAME"'.spec"
                deps_txt=$(rpmspec -q --buildrequires --define "punto_version $V" "$spec")
                mapfile -t deps <<< "$deps_txt"
                '"$zypper"' install --no-recommends "${deps[@]// /}"
                topdir=$(rpm -E %_topdir)
                mkdir -p "$topdir/SOURCES"
                cp /work/'"$PKGNAME"'-$V.tar.gz "$topdir/SOURCES/"
                rpmbuild -bb --define "punto_version $V" "$spec"
                cp "$topdir"/RPMS/x86_64/'"$PKGNAME"'-$V-*.x86_64.rpm /work/out/'"$RPM_CHANGELOG_CHECK"
            prepare="$zypper refresh"
            install_pkg="$zypper"' install --allow-unsigned-rpm "$PKG"'
            remove_pkg="$zypper remove $PKGNAME"
            is_installed='rpm -q "$1"'
            list_files='rpm -ql '"$PKGNAME"
            pkg_version='rpm -q --qf "%{VERSION} %{RELEASE}\n" '"$PKGNAME"
            ;;
        *)
            echo "Target $1: not implemented" >&2
            return 1
            ;;
    esac
}

# Runs as root in the build container.
container_build() {
    set -euo pipefail
    mkdir -p /work/out /tmp/src
    tar -xzf "/work/$PKGNAME-$V.tar.gz" -C /tmp/src
    SRC=/tmp/src/$PKGNAME-$V
    eval "$BUILD_SCRIPT"
}

# Runs as root in a fresh container of the same image; prints PASS/FAIL lines and exits with the
# number of failures. Scenario names are those of the packaging specification.
container_checks() {
    set -uo pipefail
    failures=0
    pass() { echo "PASS: $*"; }
    fail() { echo "FAIL: $*"; failures=$((failures + 1)); }
    is_installed() { eval "$IS_INSTALLED"; }

    eval "$PREPARE" > /tmp/prepare.log 2>&1 || { cat /tmp/prepare.log; echo "FAIL: preparing the container"; exit 1; }
    PKG=$(ls /work/out/$PKG_GLOB)

    if is_installed fcitx5 > /dev/null 2>&1; then
        fcitx5_before=yes
    else
        fcitx5_before=no
    fi

    if ! eval "$INSTALL_PKG" > /tmp/install.log 2>&1; then
        cat /tmp/install.log
        echo "FAIL: installing the package"
        exit 1
    fi
    cat /tmp/install.log

    # Directories of the distribution's own Fcitx5 addons: the library directory holds libunicode.so,
    # the addon directory holds unicode.conf.
    unicode_lib=$(find /usr -name libunicode.so -path '*fcitx5*' -print -quit)
    unicode_conf=$(find /usr/share -name unicode.conf -path '*/fcitx5/addon/*' -print -quit)
    eval "$LIST_FILES" | sort > /tmp/files.txt
    echo "Package files:"; sed 's/^/  /' /tmp/files.txt
    if [[ -n $unicode_lib && -n $unicode_conf ]]; then
        libdir=$(dirname "$unicode_lib")
        addondir=$(dirname "$unicode_conf")
        echo "Fcitx5 addon library directory: $libdir; addon directory: $addondir"
    else
        # Not a failure of its own: the checks below fail, and this says why.
        libdir=/nonexistent addondir=/nonexistent
        echo "No Fcitx5 of the distribution found after install (no libunicode.so or unicode.conf)"
    fi

    if grep -qx "$libdir/libpunto.so" /tmp/files.txt && [[ -f $libdir/libpunto.so ]] &&
        grep -qx "$addondir/punto.conf" /tmp/files.txt && [[ -f $addondir/punto.conf ]] &&
        grep -qx "$LICENSE_PATH" /tmp/files.txt && grep -q "Permission is hereby granted, free of charge" "$LICENSE_PATH"; then
        pass "Package installs the addon and the license"
    else
        fail "Package installs the addon and the license"
    fi

    read -r got_version got_release < <(eval "$PKG_VERSION")
    if [[ $got_version == "$V" && $got_release =~ ^1(\.|$) ]]; then
        pass "Package version follows the project version ($got_version-$got_release)"
    else
        fail "Package version follows the project version (got '$got_version-$got_release', expected $V-1)"
    fi

    if [[ $fcitx5_before == no ]] && is_installed fcitx5 > /dev/null 2>&1; then
        pass "Installing pulls in Fcitx5"
    else
        fail "Installing pulls in Fcitx5 (installed before: $fcitx5_before)"
    fi

    if [[ -f $libdir/libpunto.so ]] && ldd "$libdir/libpunto.so" > /tmp/ldd.txt 2>&1 &&
        ! grep -q "not found" /tmp/ldd.txt; then
        pass "Addon libraries resolve after install"
    else
        cat /tmp/ldd.txt 2> /dev/null
        fail "Addon libraries resolve after install"
    fi

    # Fcitx5 without a desktop: only the punto addon (and what it needs) is enabled.
    timeout 10 fcitx5 --disable=all --enable=punto > /tmp/fcitx5.log 2>&1
    if grep -q "Loaded addon punto" /tmp/fcitx5.log; then
        pass "Fcitx5 loads the installed addon"
    else
        cat /tmp/fcitx5.log
        fail "Fcitx5 loads the installed addon"
    fi

    if grep -q "fcitx5 -r" /tmp/install.log; then
        pass "Install tells the user to restart Fcitx5"
    else
        fail "Install tells the user to restart Fcitx5"
    fi

    # Only regular files and links are checked: shared directories stay with their owners.
    : > /tmp/owned.txt
    while IFS= read -r f; do
        if [[ -f $f || -L $f ]]; then echo "$f" >> /tmp/owned.txt; fi
    done < /tmp/files.txt
    if eval "$REMOVE_PKG" > /tmp/remove.log 2>&1; then
        left=$(while IFS= read -r f; do [[ -e $f || -L $f ]] && echo "$f"; done < /tmp/owned.txt)
        if [[ -s /tmp/owned.txt && -z $left ]]; then
            pass "Removal leaves no files ($(wc -l < /tmp/owned.txt) files removed)"
        else
            fail "Removal leaves no files (left: ${left:-none}; files checked: $(wc -l < /tmp/owned.txt))"
        fi
    else
        cat /tmp/remove.log
        fail "Removal leaves no files (removal failed)"
    fi

    exit "$failures"
}

build_target() {
    local target=$1
    configure_target "$target"
    # A failed run must not leave the package of an earlier commit behind.
    mkdir -p "$repo_root/dist/$target"
    rm -f "$repo_root/dist/$target"/*
    if [[ -n $(git -C "$repo_root" status --porcelain --untracked-files=no) ]]; then
        echo "Note: uncommitted changes are not packaged; the package is built from HEAD." >&2
    fi

    local work
    work=$(mktemp -d)
    # shellcheck disable=SC2064
    trap "podman unshare rm -rf '$work' 2>/dev/null || rm -rf '$work'" EXIT

    echo "==> $target: source tarball of $(git -C "$repo_root" rev-parse --short HEAD) (version $version)"
    git -C "$repo_root" archive --format=tar.gz --prefix="$PKGNAME-$version/" \
        -o "$work/$PKGNAME-$version.tar.gz" HEAD

    echo "==> $target: building in $image"
    if ! podman run --rm -v "$work:/work:Z" \
        -e V="$version" -e PKGNAME="$PKGNAME" -e BUILD_SCRIPT="$build_script" \
        "$image" bash -c "$(declare -f container_build); container_build" 2>&1 | tee "$work/build.log"; then
        if grep -qE "[1-9][0-9]* tests failed out of" "$work/build.log"; then
            fail "Package build runs the tests ($(grep -E "[1-9][0-9]* tests failed out of" "$work/build.log" | tail -1))"
        else
            fail "Script builds the package of a distribution (the package build failed)"
        fi
        return 1
    fi

    local files=("$work"/out/$pkg_glob)
    if [[ ${#files[@]} -eq 1 && -f ${files[0]} ]]; then
        echo "Package file: $(basename "${files[0]}")"
    else
        fail "Script builds the package of a distribution (package files: ${files[*]})"
        return 1
    fi
    # ctest summary line: "100% tests passed, 0 tests failed out of N" or, newer, "100% tests passed out of N".
    if grep -qE "^100% tests passed(, 0 tests failed)? out of [1-9]" "$work/build.log"; then
        pass "Package build runs the tests ($(grep -oE "out of [0-9]+" "$work/build.log" | tail -1))"
    else
        fail "Package build runs the tests"
        return 1
    fi

    echo "==> $target: checking in a fresh $image container"
    podman run --rm -v "$work:/work:Z" \
        -e V="$version" -e PKG_GLOB="$pkg_glob" -e LICENSE_PATH="$license_path" \
        -e PREPARE="$prepare" -e INSTALL_PKG="$install_pkg" -e REMOVE_PKG="$remove_pkg" \
        -e IS_INSTALLED="$is_installed" -e LIST_FILES="$list_files" -e PKG_VERSION="$pkg_version" \
        "$image" bash -c "$(declare -f container_checks); container_checks" ||
        { echo "==> $target: checks failed" >&2; return 1; }

    cp "${files[0]}" "$repo_root/dist/$target/"
    pass "Script builds the package of a distribution (dist/$target/$(basename "${files[0]}"))"

    podman unshare rm -rf "$work" 2>/dev/null || rm -rf "$work"
    trap - EXIT
}

for target in "${selected[@]}"; do
    build_target "$target"
done
