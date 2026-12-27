# Built by tools/package/build.sh, which passes the project version as punto_version and provides the
# source tarball made from HEAD with `git archive`. One spec for Fedora and openSUSE.
%{!?punto_version:%global punto_version 0.4.1}

Name:           fcitx5-punto
Version:        %{punto_version}
Release:        1%{?dist}
Summary:        Fcitx5 addon that converts text typed in the wrong keyboard layout
License:        MIT
Packager:       Pet Projects DevLab <pet.projects@devlab.by>
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  gcc-c++
# msgfmt for the translations.
%if 0%{?suse_version}
BuildRequires:  gettext-tools
%else
BuildRequires:  gettext
%endif
BuildRequires:  cmake(Fcitx5Core)
BuildRequires:  cmake(Fcitx5Config)
BuildRequires:  cmake(Fcitx5Utils)
BuildRequires:  cmake(Fcitx5ModuleClipboard)
BuildRequires:  cmake(Fcitx5ModuleTestFrontend)
# The test modules themselves (libtestfrontend.so, libtestui.so) are in the runtime package.
BuildRequires:  fcitx5
BuildRequires:  cmake(Qt6Widgets) >= 6.4
BuildRequires:  cmake(Qt6DBus) >= 6.4
# dbus-run-session for the tray tests; zypper does not find it by its path.
%if 0%{?suse_version}
BuildRequires:  dbus-1-daemon
%else
BuildRequires:  dbus-daemon
%endif
# The glibc locale sources: the decimal separator test builds a Russian locale from them.
%if 0%{?suse_version}
BuildRequires:  glibc-i18ndata
%else
BuildRequires:  glibc-locale-source
%endif
BuildRequires:  cmake(Catch2) >= 3
Requires:       fcitx5

%description
Punto converts the last word typed in the wrong keyboard layout (Russian and English) on a hotkey and
switches the keyboard layout, with undo.

%package -n punto
Summary:        Tray program for the keyboard layout converter Punto
# The exact version: both packages are built together, and the tray relies on the addon's options.
Requires:       %{name}%{?_isa} = %{version}-%{release}
Requires:       fcitx5-configtool
Requires:       hicolor-icon-theme

%description -n punto
Punto converts text typed in the wrong keyboard layout (Russian and English) on a hotkey. This package
adds a tray icon that turns the Fcitx5 addon on and off and opens its settings.

%prep
%autosetup

%build
%cmake -DPUNTO_TRAY=ON
%cmake_build

%install
%cmake_install
%find_lang %{name}

%check
%ctest

%post
echo "fcitx5-punto: log out and in again so that Punto is loaded."

%post -n punto
echo "punto: log out and in again."

%files -f %{name}.lang
%license LICENSE
%{_libdir}/fcitx5/libpunto.so
%{_datadir}/fcitx5/addon/punto.conf

%files -n punto
%license LICENSE
%{_bindir}/punto
%{_datadir}/applications/punto.desktop
%{_datadir}/icons/hicolor/scalable/apps/punto.svg
%config(noreplace) %{_sysconfdir}/xdg/autostart/punto.desktop

%changelog
* Wed Dec 23 2026 Pet Projects DevLab <pet.projects@devlab.by> - 0.4.1-1
- The install output says to log out and in again; no change in behavior.

* Wed Dec 23 2026 Pet Projects DevLab <pet.projects@devlab.by> - 0.4.0-1
- Shared conversion controller; no change in behavior.

* Wed Dec 23 2026 Pet Projects DevLab <pet.projects@devlab.by> - 0.3.2-1
- Fix a layout switch when the modifier is released before Pause.

* Tue Dec 22 2026 Pet Projects DevLab <pet.projects@devlab.by> - 0.3.1-1
- Add the Russian translation of the Fcitx5 settings page.

* Tue Dec 22 2026 Pet Projects DevLab <pet.projects@devlab.by> - 0.3.0-1
- Add actions on the selected text: conversion, case change and transliteration.
- Add number to words for the selected number or money amount.
- Add program exceptions: Punto leaves the excluded programs alone.

* Tue Dec 22 2026 Pet Projects DevLab <pet.projects@devlab.by> - 0.2.0-1
- Add the package punto with the tray program.

* Mon Dec 21 2026 Pet Projects DevLab <pet.projects@devlab.by> - 0.1.0-1
- First package.
