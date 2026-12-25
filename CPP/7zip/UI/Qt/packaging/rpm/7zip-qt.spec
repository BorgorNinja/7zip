%global debug_package %{nil}

Name:           7zip-qt
Version:        26.06
Release:        1%{?dist}
Summary:        7-Zip File Manager and GUI for Linux (Qt6)

License:        LGPL-2.1-or-later AND BSD-3-Clause AND BSD-2-Clause AND LicenseRef-unRAR
URL:            https://www.7-zip.org/
Source0:        7zip-%{version}.tar.gz

BuildRequires:  gcc-c++
BuildRequires:  make
BuildRequires:  libglvnd-devel
%if 0%{?suse_version}
BuildRequires:  qt6-base-devel
%else
BuildRequires:  qt6-qtbase-devel
%endif

%if 0%{?suse_version}
Requires:       libQt6Widgets6
Requires:       libQt6Gui6
Requires:       libQt6Core6
%else
Requires:       qt6-qtbase-gui
Requires:       qt6-qtbase
%endif
Requires:       hicolor-icon-theme
Requires:       shared-mime-info
Requires:       xdg-utils

%description
Native Qt6 Widgets port of the 7-Zip File Manager (7zFM) and standalone
graphical archive tool (7zG), backed by the full-format 7z.so library.

%prep
%autosetup -n 7zip-%{version}

%build
%{__make} -C CPP/7zip/UI/Qt all

%check
QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= %{__make} -C CPP/7zip/UI/Qt check

%install
DESTDIR=%{buildroot} PREFIX=%{_prefix} LIBDIR_NAME=%{_lib} SKIP_UPDATE_DB=1 \
    %{__make} -C CPP/7zip/UI/Qt install

%post
update-mime-database %{_datadir}/mime >/dev/null 2>&1 || :
update-desktop-database %{_datadir}/applications >/dev/null 2>&1 || :
gtk-update-icon-cache -q -t -f %{_datadir}/icons/hicolor >/dev/null 2>&1 || :

%postun
update-mime-database %{_datadir}/mime >/dev/null 2>&1 || :
update-desktop-database %{_datadir}/applications >/dev/null 2>&1 || :
gtk-update-icon-cache -q -t -f %{_datadir}/icons/hicolor >/dev/null 2>&1 || :

%files
%{_bindir}/7zFM
%{_bindir}/7zG
%dir %{_libdir}/7zip-qt
%{_libdir}/7zip-qt/7zFM
%{_libdir}/7zip-qt/7zG
%{_libdir}/7zip-qt/7z.so
%{_datadir}/applications/7zFM.desktop
%{_datadir}/applications/7zG.desktop
%{_datadir}/mime/packages/7zip-qt.xml
%{_datadir}/icons/hicolor/*/apps/7zip.png
%dir %{_datadir}/doc/7zip-qt
%{_datadir}/doc/7zip-qt/*

%changelog
* Thu Dec 24 2026 7-Zip Linux Qt Maintainers <7zip-qt@users.noreply.github.com> - 26.06-1
- Initial Qt6 Linux GUI package (7zFM, 7zG, 7z.so)
