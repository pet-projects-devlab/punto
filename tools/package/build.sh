#!/usr/bin/env bash
# Build and check the packages fcitx5-punto (the Fcitx5 addon) and punto (the tray program) of a
# distribution in podman containers.
#
# Usage: tools/package/build.sh <ubuntu|fedora|opensuse|arch|all>
#
# Runs on a Linux host with git and podman, from a git checkout. Both packages are built from HEAD
# (uncommitted changes are not packaged) in one run and checked in two clean containers of the same
# distribution: the addon alone, then both packages. When every check passed, the two package files are
# copied to dist/<target>/; install them in one command. Every check prints "PASS: <scenario>" or
# "FAIL: <scenario>"; any failed step or check makes the script exit non-zero.
set -euo pipefail

readonly TARGETS=(ubuntu fedora opensuse arch)
# The recipes and the source tarball have the name of the addon package.
readonly PKGNAME=fcitx5-punto
readonly TRAY_PKGNAME=punto
# What the package punto installs besides its license.
readonly TRAY_FILES='/usr/bin/punto
/usr/share/applications/punto.desktop
/etc/xdg/autostart/punto.desktop
/usr/share/icons/hicolor/scalable/apps/punto.svg'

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
# must name the project version, like debian/changelog for the ubuntu target. Both packages have it.
readonly RPM_CHANGELOG_CHECK='
                changelog=$(rpm -qp --changelog /work/out/'"$PKGNAME"'-*.rpm | head -1)
                if [[ $changelog != *" - $V-1" ]]; then
                    echo "The spec %changelog has \"$changelog\", the project version is $V-1" >&2
                    exit 1
                fi'

# ---------------------------------------------------------------------------------------------
# Per-target settings.
#   image         container image of the distribution
#   build_script  runs as root in the build container: /work holds the tarball, V is the version, SRC
#                 the unpacked source tree; ends with `collect <directory of the package files>`
#   addon_glob, tray_glob  package file name patterns of the two packages
#   prepare       refreshes the package database in a check container
# Commands on package files ("$@"):
#   install_files     installs them the way a user does
#   install_required  installs them with required dependencies only, without recommended packages
# Commands on a package name ("$1"):
#   remove_pkg    removes the package
#   purge_pkg     removes the package with its configuration files
#   is_installed  succeeds when the package is installed
#   list_files    lists the files of the installed package
#   pkg_version   prints "<version> <release>" of the installed package
#   license_path  prints where the package installs the license text
# install_dbus_run  installs dbus-run-session, a tool of the checks
# ---------------------------------------------------------------------------------------------
configure_target() {
    case "$1" in
        arch)
            image=docker.io/manjarolinux/base:latest
            addon_glob="$PKGNAME-$version-*-x86_64.pkg.tar.zst"
            tray_glob="$TRAY_PKGNAME-$version-*-x86_64.pkg.tar.zst"
            build_script='
                pacman -Syu --noconfirm --needed base-devel sudo
                id -u builder > /dev/null 2>&1 || useradd -m builder
                echo "builder ALL=(ALL) NOPASSWD: ALL" > /etc/sudoers.d/builder
                install -d -o builder /build
                cp "$SRC"/packaging/arch/* /work/'"$PKGNAME"'-$V.tar.gz /build/
                sed -i "s/^pkgver=.*/pkgver=$V/" /build/PKGBUILD
                chown -R builder /build
                su builder -c "cd /build && PACKAGER=\"Pet Projects <pet.projects@devlab.by>\" makepkg --syncdeps --noconfirm"
                collect /build'
            prepare='pacman -Syu --noconfirm'
            install_files='pacman -U --noconfirm "$@"'
            install_required=$install_files
            install_dbus_run='pacman -S --noconfirm --needed dbus'
            remove_pkg='pacman -R --noconfirm "$1"'
            purge_pkg=$remove_pkg
            is_installed='pacman -Q "$1"'
            list_files='pacman -Qlq "$1"'
            pkg_version='pacman -Q "$1" | awk "{print \$2}" | sed -E "s/^(.*)-([^-]*)$/\1 \2/"'
            license_path='echo "/usr/share/licenses/$1/LICENSE"'
            ;;
        ubuntu)
            image=docker.io/library/ubuntu:24.04
            addon_glob="${PKGNAME}_$version-*_amd64.deb"
            tray_glob="${TRAY_PKGNAME}_$version-*_amd64.deb"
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
                collect ..'
            prepare='apt-get update'
            local apt='DEBIAN_FRONTEND=noninteractive apt-get -y'
            install_files="$apt"' install "$@"'
            install_required="$apt"' install --no-install-recommends "$@"'
            install_dbus_run="$apt install --no-install-recommends dbus-daemon"
            remove_pkg="$apt"' remove "$1"'
            purge_pkg="$apt"' purge "$1"'
            is_installed='dpkg-query -W -f="\${Status}" "$1" 2> /dev/null | grep -q "install ok installed"'
            list_files='dpkg-query -L "$1"'
            pkg_version='dpkg-query -W -f="\${Version}" "$1" | sed -E "s/^(.*)-([^-]*)$/\1 \2/"'
            license_path='echo "/usr/share/doc/$1/copyright"'
            ;;
        fedora)
            # The current stable Fedora release when this target was written.
            image=registry.fedoraproject.org/fedora:45
            addon_glob="$PKGNAME-$version-*.x86_64.rpm"
            tray_glob="$TRAY_PKGNAME-$version-*.x86_64.rpm"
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
                collect ~/rpmbuild/RPMS/x86_64'"$RPM_CHANGELOG_CHECK"
            prepare="$dnf makecache"
            install_files="$dnf"' install "$@"'
            install_required="$dnf"' --setopt=install_weak_deps=False install "$@"'
            install_dbus_run="$dnf --setopt=install_weak_deps=False install dbus-daemon"
            remove_pkg="$dnf"' remove "$1"'
            purge_pkg=$remove_pkg
            is_installed='rpm -q "$1"'
            list_files='rpm -ql "$1"'
            pkg_version='rpm -q --qf "%{VERSION} %{RELEASE}\n" "$1"'
            license_path='echo "/usr/share/licenses/$1/LICENSE"'
            ;;
        opensuse)
            image=registry.opensuse.org/opensuse/tumbleweed:latest
            addon_glob="$PKGNAME-$version-*.x86_64.rpm"
            tray_glob="$TRAY_PKGNAME-$version-*.x86_64.rpm"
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
                collect "$topdir/RPMS/x86_64"'"$RPM_CHANGELOG_CHECK"
            prepare="$zypper refresh"
            install_files="$zypper"' install --allow-unsigned-rpm "$@"'
            install_required="$zypper"' install --no-recommends --allow-unsigned-rpm "$@"'
            install_dbus_run="$zypper install --no-recommends dbus-1-daemon"
            remove_pkg="$zypper"' remove "$1"'
            purge_pkg=$remove_pkg
            is_installed='rpm -q "$1"'
            list_files='rpm -ql "$1"'
            pkg_version='rpm -q --qf "%{VERSION} %{RELEASE}\n" "$1"'
            license_path='echo "/usr/share/licenses/$1/LICENSE"'
            ;;
        *)
            echo "Target $1: not implemented" >&2
            return 1
            ;;
    esac
}

# Runs in the build container: copies the package files from the directory "$1" to /work/out. A missing
# one is reported by build_target.
collect() {
    local file
    for file in "$1"/$ADDON_GLOB "$1"/$TRAY_GLOB; do
        if [[ -f $file ]]; then cp "$file" /work/out/; fi
    done
}

# Runs as root in the build container.
container_build() {
    set -euo pipefail
    mkdir -p /work/out /tmp/src
    tar -xzf "/work/$PKGNAME-$V.tar.gz" -C /tmp/src
    SRC=/tmp/src/$PKGNAME-$V
    eval "$BUILD_SCRIPT"
}

# ---------------------------------------------------------------------------------------------
# The functions below run as root in a fresh container of the same image. They print PASS/FAIL lines and
# count the failures. Scenario names are those of the packaging specification.
# ---------------------------------------------------------------------------------------------
readonly CHECK_FUNCTIONS=(start_checks count_failure is_installed license_installed installed_files
    libraries_resolve check_version check_removal tray_session addon_checks tray_checks)

start_checks() {
    set -uo pipefail
    failures=0
    # The script's own `fail` does not count.
    fail() { count_failure "$@"; }
    if ! eval "$PREPARE" > /tmp/prepare.log 2>&1; then
        cat /tmp/prepare.log
        echo "FAIL: preparing the container"
        exit 1
    fi
    addon_file=$(ls /work/out/$ADDON_GLOB)
    tray_file=$(ls /work/out/$TRAY_GLOB)
}

count_failure() {
    echo "FAIL: $*"
    failures=$((failures + 1))
}

is_installed() { eval "$IS_INSTALLED" > /dev/null 2>&1; }

# The files the installed package "$1" owns, without directories: shared ones stay with their owners.
installed_files() {
    local f
    eval "$LIST_FILES" | sort | while IFS= read -r f; do
        if [[ -f $f || -L $f ]]; then echo "$f"; fi
    done
}

# The package "$1" owns the MIT license text.
license_installed() {
    local path
    path=$(eval "$LICENSE_PATH")
    installed_files "$1" | grep -x "$path" > /dev/null &&
        grep -q "Permission is hereby granted, free of charge" "$path"
}

# Every shared library the file "$1" needs is found.
libraries_resolve() {
    if [[ -f $1 ]] && ldd "$1" > /tmp/ldd.txt 2>&1 && ! grep -q "not found" /tmp/ldd.txt; then
        return 0
    fi
    cat /tmp/ldd.txt 2> /dev/null
    return 1
}

# check_version <package> <scenario>
check_version() {
    local got_version got_release
    read -r got_version got_release < <(eval "$PKG_VERSION")
    if [[ $got_version == "$V" && $got_release =~ ^1(\.|$) ]]; then
        pass "$2 ($got_version-$got_release)"
    else
        fail "$2 (got '$got_version-$got_release', expected $V-1)"
    fi
}

# check_removal <package> <scenario> [<package that must stay installed>]
check_removal() {
    local count left
    installed_files "$1" > /tmp/owned.txt
    count=$(wc -l < /tmp/owned.txt)
    if ! eval "$REMOVE_PKG" > /tmp/remove.log 2>&1; then
        cat /tmp/remove.log
        fail "$2 (removal failed)"
        return
    fi
    left=$(while IFS= read -r f; do if [[ -e $f || -L $f ]]; then echo "$f"; fi; done < /tmp/owned.txt)
    if [[ $count -eq 0 || -n $left ]]; then
        fail "$2 (left: ${left:-none}; files checked: $count)"
    elif is_installed "$1"; then
        fail "$2 ($1 is still installed)"
    elif [[ -n ${3:-} ]] && ! is_installed "$3"; then
        fail "$2 ($3 is gone too)"
    else
        pass "$2 ($count files removed)"
    fi
}

# The package fcitx5-punto alone.
addon_checks() {
    local fcitx5_before=no unicode_lib unicode_conf libdir addondir present f
    if is_installed fcitx5; then fcitx5_before=yes; fi

    set -- "$addon_file"
    if ! eval "$INSTALL_FILES" > /tmp/install.log 2>&1; then
        cat /tmp/install.log
        fail "installing $PKGNAME"
        return
    fi
    cat /tmp/install.log

    # Directories of the distribution's own Fcitx5 addons: the library directory holds libunicode.so,
    # the addon directory holds unicode.conf.
    unicode_lib=$(find /usr -name libunicode.so -path '*fcitx5*' -print -quit)
    unicode_conf=$(find /usr/share -name unicode.conf -path '*/fcitx5/addon/*' -print -quit)
    installed_files "$PKGNAME" > /tmp/files.txt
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

    if grep -qx "$libdir/libpunto.so" /tmp/files.txt && grep -qx "$addondir/punto.conf" /tmp/files.txt &&
        license_installed "$PKGNAME"; then
        pass "Package installs the addon and the license"
    else
        fail "Package installs the addon and the license"
    fi

    # The file list, not the file system: container images leave translations out when they install packages.
    if (set -- "$PKGNAME" && eval "$LIST_FILES") | grep -x /usr/share/locale/ru/LC_MESSAGES/fcitx5-punto.mo &&
        grep '^Comment\[ru\]=' "$addondir/punto.conf"; then
        pass "Addon package contains the Russian translation"
    else
        fail "Addon package contains the Russian translation"
    fi

    present=$(while IFS= read -r f; do if [[ -e $f || -L $f ]]; then echo "$f"; fi; done <<< "$TRAY_FILES")
    if [[ -z $present ]] && ! is_installed "$TRAY_PKGNAME"; then
        pass "Addon package has no tray files"
    else
        fail "Addon package has no tray files (found: ${present//$'\n'/ }; package $TRAY_PKGNAME installed: $(is_installed "$TRAY_PKGNAME" && echo yes || echo no))"
    fi

    check_version "$PKGNAME" "Package version follows the project version"

    if [[ $fcitx5_before == no ]] && is_installed fcitx5; then
        pass "Installing pulls in Fcitx5"
    else
        fail "Installing pulls in Fcitx5 (installed before: $fcitx5_before)"
    fi

    if libraries_resolve "$libdir/libpunto.so"; then
        pass "Addon libraries resolve after install"
    else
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

    check_removal "$PKGNAME" "Removal leaves no files"
}

# Runs on a private session bus: the installed tray program must turn on the installed addon that was
# saved as off, and keep running.
tray_session() {
    local conf=$HOME/.config/fcitx5/conf/punto.conf fcitx5_pid tray_pid problem=""
    wait_for() {
        local tenths=$1 i
        shift
        for ((i = 0; i < tenths; i++)); do
            if "$@"; then return 0; fi
            sleep 0.1
        done
        return 1
    }
    addons_loaded() {
        grep -q "Loaded addon dbus" /tmp/session-fcitx5.log && grep -q "Loaded addon punto" /tmp/session-fcitx5.log
    }

    mkdir -p "$(dirname "$conf")"
    echo "Enabled=False" > "$conf"
    # `keyboard` is needed by the addon `dbus`, which answers the tray.
    fcitx5 --disable=all --enable=keyboard,dbus,punto > /tmp/session-fcitx5.log 2>&1 &
    fcitx5_pid=$!
    if ! wait_for 200 addons_loaded; then
        problem="Fcitx5 did not load the addons dbus and punto"
    elif ! grep -qx "Enabled=False" "$conf"; then
        problem="Punto was not off before the tray started"
    else
        QT_QPA_PLATFORM=offscreen /usr/bin/punto > /tmp/session-tray.log 2>&1 &
        tray_pid=$!
        # Newer Fcitx5 versions save an option that has its default value as a comment.
        if ! wait_for 100 grep -qxE "(# )?Enabled=True" "$conf"; then
            problem="Punto was not turned on"
        fi
        # The program must outlive the call that turned Punto on.
        sleep 1
        if ! kill -0 "$tray_pid" 2> /dev/null; then problem="${problem:+$problem; }the tray program ended"; fi
    fi
    if [[ -n $problem ]]; then
        echo "$problem"
        echo "$conf:"; cat "$conf"
        echo "Fcitx5 log:"; cat /tmp/session-fcitx5.log
        echo "Tray log:"; cat /tmp/session-tray.log 2> /dev/null
    fi
    kill ${tray_pid:+"$tray_pid"} "$fcitx5_pid" 2> /dev/null
    wait
    [[ -z $problem ]]
}

# The package punto with fcitx5-punto. Only required dependencies are installed: a recommended package
# could hide a missing dependency.
tray_checks() {
    local tool_before=no missing="" f

    set -- "$tray_file"
    if eval "$INSTALL_REQUIRED" > /tmp/alone.log 2>&1; then
        fail "Tray package needs the addon of the same version (it was installed without the addon)"
    elif is_installed "$TRAY_PKGNAME"; then
        cat /tmp/alone.log
        fail "Tray package needs the addon of the same version (it is installed in spite of the error)"
    elif ! grep -E "$PKGNAME(\(x86-64\))? ?\(?= ?${V//./\\.}-1" /tmp/alone.log; then
        cat /tmp/alone.log
        fail "Tray package needs the addon of the same version (the output does not name $PKGNAME = $V-1)"
    else
        pass "Tray package needs the addon of the same version"
    fi
    # The later checks still report when it was installed after all.
    if is_installed "$TRAY_PKGNAME"; then
        set -- "$TRAY_PKGNAME"
        eval "$REMOVE_PKG" > /dev/null 2>&1
    fi

    if command -v fcitx5-config-qt > /dev/null; then tool_before=yes; fi
    set -- "$addon_file" "$tray_file"
    if ! eval "$INSTALL_REQUIRED" > /tmp/install.log 2>&1; then
        cat /tmp/install.log
        fail "installing $PKGNAME and $TRAY_PKGNAME"
        return
    fi
    cat /tmp/install.log

    if [[ $tool_before == no ]] && command -v fcitx5-configtool > /dev/null && command -v fcitx5-config-qt > /dev/null; then
        pass "Installing pulls in the configuration tool"
    else
        fail "Installing pulls in the configuration tool (installed before: $tool_before)"
    fi

    installed_files "$TRAY_PKGNAME" > /tmp/files.txt
    echo "Package files:"; sed 's/^/  /' /tmp/files.txt
    while IFS= read -r f; do
        if ! grep -qx "$f" /tmp/files.txt; then missing+=" $f"; fi
    done <<< "$TRAY_FILES"
    license_installed "$TRAY_PKGNAME" || missing+=" license"
    if [[ -z $missing ]]; then
        pass "Tray package installs the program and its entries"
    else
        fail "Tray package installs the program and its entries (missing:$missing)"
    fi

    check_version "$TRAY_PKGNAME" "Tray package version follows the project version"

    if libraries_resolve /usr/bin/punto; then
        pass "Tray libraries resolve after install"
    else
        fail "Tray libraries resolve after install"
    fi

    if grep -q "start Punto from the application menu" /tmp/install.log; then
        pass "Install tells the user how to start the tray"
    else
        fail "Install tells the user how to start the tray"
    fi

    # A tool of this check, installed only after the dependency checks.
    if ! command -v dbus-run-session > /dev/null; then
        eval "$INSTALL_DBUS_RUN" > /tmp/dbus-run.log 2>&1 || cat /tmp/dbus-run.log
    fi
    # The time limit covers a program that does not end when asked to.
    if timeout -k 5 60 dbus-run-session -- bash -c "$(declare -f tray_session); tray_session"; then
        pass "Installed tray turns on the installed addon"
    else
        fail "Installed tray turns on the installed addon"
    fi

    check_removal "$TRAY_PKGNAME" "Removing the tray keeps the addon" "$PKGNAME"
}

# Runs the checks function "$1" in a fresh container; "$2" is the command that removes a package there.
# Uses the settings of configure_target and the variables of build_target.
run_checks() {
    echo "==> $target: $1 in a fresh $image container"
    podman run --rm -v "$work:/work:Z" \
        -e V="$version" -e PKGNAME="$PKGNAME" -e TRAY_PKGNAME="$TRAY_PKGNAME" -e TRAY_FILES="$TRAY_FILES" \
        -e ADDON_GLOB="$addon_glob" -e TRAY_GLOB="$tray_glob" -e PREPARE="$prepare" \
        -e INSTALL_FILES="$install_files" -e INSTALL_REQUIRED="$install_required" \
        -e INSTALL_DBUS_RUN="$install_dbus_run" -e REMOVE_PKG="$2" -e IS_INSTALLED="$is_installed" \
        -e LIST_FILES="$list_files" -e PKG_VERSION="$pkg_version" -e LICENSE_PATH="$license_path" \
        "$image" bash -c "$(declare -f pass "${CHECK_FUNCTIONS[@]}"); start_checks; $1; exit \$failures"
}

build_target() {
    local target=$1
    configure_target "$target"
    if [[ -n $(git -C "$repo_root" status --porcelain --untracked-files=no) ]]; then
        echo "Note: uncommitted changes are not packaged; the packages are built from HEAD." >&2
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
        -e ADDON_GLOB="$addon_glob" -e TRAY_GLOB="$tray_glob" \
        "$image" bash -c "$(declare -f collect container_build); container_build" 2>&1 | tee "$work/build.log"; then
        if grep -qE "[1-9][0-9]* tests failed out of" "$work/build.log"; then
            fail "Package build runs the tests ($(grep -E "[1-9][0-9]* tests failed out of" "$work/build.log" | tail -1))"
        else
            fail "Script builds the package of a distribution (the package build failed)"
        fi
        return 1
    fi

    # Exactly one file per package.
    local addon=("$work"/out/$addon_glob) tray=("$work"/out/$tray_glob) all=("$work"/out/*)
    if [[ ${#addon[@]} -eq 1 && -f ${addon[0]} && ${#tray[@]} -eq 1 && -f ${tray[0]} ]]; then
        echo "Package files: ${addon[0]##*/} ${tray[0]##*/}"
    else
        fail "Script builds the package of a distribution (expected one $addon_glob and one $tray_glob, found: ${all[*]##*/})"
        return 1
    fi
    # ctest summary line: "100% tests passed, 0 tests failed out of N" or, newer, "100% tests passed out of N".
    if grep -qE "^100% tests passed(, 0 tests failed)? out of [1-9]" "$work/build.log" &&
        grep -qE "punto_tray_tests \.+ +Passed" "$work/build.log"; then
        pass "Package build runs the tests ($(grep -oE "out of [0-9]+" "$work/build.log" | tail -1))"
    else
        fail "Package build runs the tests"
        return 1
    fi
    # CMake leaves this test out when it cannot build a Russian locale, so its own result is required.
    local locale_test="Decimal separator comes from the locale"
    if grep -qE "$locale_test \.+ +Passed" "$work/build.log"; then
        pass "Package build runs the decimal separator test"
    else
        fail "Package build runs the decimal separator test (\"$locale_test\" did not run: are the glibc locale sources among the build dependencies?)"
        return 1
    fi

    # Both containers always run, so that one run reports every failed check.
    local failed=0
    run_checks addon_checks "$remove_pkg" || failed=1
    run_checks tray_checks "$purge_pkg" || failed=1
    [[ $failed -eq 0 ]] || { echo "==> $target: checks failed" >&2; return 1; }

    cp "${addon[0]}" "${tray[0]}" "$repo_root/dist/$target/"
    pass "Script builds the package of a distribution (dist/$target/: ${addon[0]##*/} ${tray[0]##*/})"

    podman unshare rm -rf "$work" 2>/dev/null || rm -rf "$work"
    trap - EXIT
}

# A failed run must not leave the packages of an earlier commit behind, also not those of the targets
# after the failed one.
for target in "${selected[@]}"; do
    mkdir -p "$repo_root/dist/$target"
    rm -f "$repo_root/dist/$target"/*
done
for target in "${selected[@]}"; do
    build_target "$target"
done
