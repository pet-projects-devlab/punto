# Built by tools/package/build.sh, which passes the project version as punto_version and provides the
# source tarball made from HEAD with `git archive`. One spec for Fedora and openSUSE.
%{!?punto_version:%global punto_version 0.2.0}

Name:           fcitx5-punto
Version:        %{punto_version}
Release:        1%{?dist}
Summary:        Fcitx5 addon that converts text typed in the wrong keyboard layout
License:        MIT
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  cmake(Fcitx5Core)
BuildRequires:  cmake(Fcitx5Config)
BuildRequires:  cmake(Fcitx5Utils)
BuildRequires:  cmake(Fcitx5ModuleClipboard)
BuildRequires:  cmake(Fcitx5ModuleTestFrontend)
# The test modules themselves (libtestfrontend.so, libtestui.so) are in the runtime package.
BuildRequires:  fcitx5
BuildRequires:  cmake(Catch2) >= 3
Requires:       fcitx5

%description
Punto converts the last word typed in the wrong keyboard layout (Russian and English) on a hotkey and
switches the keyboard layout, with undo.

%prep
%autosetup

%build
%cmake
%cmake_build

%install
%cmake_install

%check
%ctest

%post
echo "fcitx5-punto: restart Fcitx5 (fcitx5 -r) or log out and in again so that Punto is loaded."

%files
%license LICENSE
%{_libdir}/fcitx5/libpunto.so
%{_datadir}/fcitx5/addon/punto.conf

%changelog
* Tue Dec 22 2026 Pet Projects <pet.projects@devlab.by> - 0.2.0-1
- Add the package punto with the tray program.

* Mon Dec 21 2026 Pet Projects <pet.projects@devlab.by> - 0.1.0-1
- First package.
