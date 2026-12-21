%global debug_package %{nil}

Name:           ro-store
Version:        1.5.1
Release:        %{?ro_release}%{!?ro_release:1}%{?dist}
Summary:        Ro-ASD application store
License:        GPL-3.0-or-later
URL:            https://github.com/Project-Ro-ASD/Ro-Store
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
BuildRequires:  appstream-qt-devel
BuildRequires:  kf6-knotifications-devel
BuildRequires:  systemd-rpm-macros
BuildRequires:  desktop-file-utils
BuildRequires:  appstream
Requires:       dnf5
Requires:       dnf5-command(download)
Requires:       dnf5daemon-server
Requires:       dnf5daemon-server-polkit
Requires:       polkit
Requires:       kf6-kirigami
Requires:       kf6-knotifications
# Fedora uygulama kataloğu: depo AppStream verisini /var/cache/swcatalog'a indiren dnf5
# eklentisi ve sürümle gelen katalog. Discover/PackageKit çıkınca eklenti ISO'dan düşmüştü;
# katalog boş kalıyor, mağaza 2 uygulama gösteriyordu.
# libdnf5-plugin-appstream: rpmlint "lib" adlı pakete doğrudan bağımlılığı hata sayar
# (explicit-lib-dependency); /etc altındaki dosyası birincil meta veride listelendiğinden
# dnf bu dosya bağımlılığını filelists olmadan çözer.
Requires:       /etc/dnf/libdnf5-plugins/appstream.conf
Requires:       appstream-data
# Donanım yazılımı güncellemeleri (Discover'ın fwupd arka ucu yerine).
Recommends:     fwupd

%description
Ro-Store is the graphical application store for Ro-ASD. It supports RPM and
Flatpak application management and Fedora system updates.

%prep
%autosetup

%build
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=%{_prefix} \
  -DCMAKE_SKIP_RPATH=ON \
  -DBUILD_TESTING=OFF
cmake --build build --parallel %{_smp_build_ncpus}

%install
DESTDIR=%{buildroot} cmake --install build

%check
desktop-file-validate build/org.projectro.RoStore.desktop
appstreamcli validate --no-net build/org.projectro.RoStore.metainfo.xml

%post
%systemd_post ro-store-firstboot.path
%systemd_user_post ro-store-update-check.timer ro-store-firstboot-notify.service

%preun
%systemd_preun ro-store-firstboot.path ro-store-firstboot.service
%systemd_user_preun ro-store-update-check.timer ro-store-firstboot-notify.service

%postun
# İlk açılış kurulumu güncellemede yeniden başlatılmaz (yarıda kalan dnf işlemi olmasın).
%systemd_postun ro-store-firstboot.path ro-store-firstboot.service

%files
%license LICENSE
%doc docs/releases/v1.5.1.md
%doc docs/navigation/README.md
%doc docs/navigation/org.projectro.RoStore.Navigation1.xml
%{_bindir}/ro-store
%{_libexecdir}/ro-store/ro-store-repo-helper
%{_libexecdir}/ro-store/ro-store-firstboot
%dir %{_datadir}/ro-store
%{_datadir}/ro-store/firstboot/
%{_unitdir}/ro-store-firstboot.path
%{_unitdir}/ro-store-firstboot.service
%{_presetdir}/80-ro-store.preset
%{_datadir}/applications/org.projectro.RoStore.desktop
%dir %{_datadir}/plasma
%dir %{_datadir}/plasma/systemsettings
%dir %{_datadir}/plasma/systemsettings/externalmodules
%{_datadir}/plasma/systemsettings/externalmodules/org.projectro.RoStore.updates.desktop
%{_datadir}/metainfo/org.projectro.RoStore.metainfo.xml
%{_datadir}/icons/hicolor/scalable/apps/ro-store.svg
%{_datadir}/knotifications6/org.projectro.RoStore.notifyrc
%{_userunitdir}/ro-store-update-check.service
%{_userunitdir}/ro-store-update-check.timer
%{_userunitdir}/ro-store-firstboot-notify.service
%{_userpresetdir}/80-ro-store.preset
%{_datadir}/polkit-1/actions/org.projectro.RoStore.repository.policy
%{_datadir}/dbus-1/services/org.projectro.RoStore.service

%changelog
* Tue Dec 22 2026 Project Ro-ASD - 1.5.1-1
- First boot: do not run in the live session, and mark an empty selection as finished
  only when the setup wizard has really completed; the installer copied the live
  marker, so the chosen applications were never installed

* Sat Dec 19 2026 Project Ro-ASD - 1.5.0-1
- Install the applications chosen on the Plasma Setup Preferences page after setup:
  ship the first-boot catalog and icons, add the ro-store-firstboot system service
  (RPM from the official repositories first, otherwise system Flathub; Firefox and
  LibreOffice are removed only after a replacement is installed and only when dnf
  removes nothing else), show the progress in Ro-Store and in a notification, and
  make the chosen browser and office suite the user's defaults.
* Fri Dec 18 2026 Project Ro-ASD - 1.4.1-1
- Require libdnf5-plugin-appstream and appstream-data: the Fedora catalog was empty
  without PackageKit. Reload the catalog when its data arrives; find installed apps
  from their desktop files.
- Let dnf5 download packages from signed repositories: no password per install and
  no install failure while the Polkit dialog is open.
- Start every search in all sources and show the selected source.
- Read the Ro-ASD catalog from the newest enabled channel.
- Install from a system-wide Flathub remote; Flathub has its own section, RPM
  sources come first.
* Thu Dec 17 2026 Project Ro-ASD - 1.4.0-1
- Show the name by system language: Software Store / Uygulama Mağazası; the
  ro-store command, package and org.projectro.RoStore identifier are unchanged.
- Pick Ro-ASD catalog names and texts by system language.
- Give dnf5 processes an empty stdin so a prompt cannot hold the system lock;
  time out history queries after 30 seconds.
* Wed Dec 16 2026 Project Ro-ASD - 1.3.0-1
- Take over Discover's duties: daily dnf and Flatpak update check with a tray icon,
  offline updates applied on any reboot with a result notification, Flatpak updates
  and system-scope removal, firmware (fwupd) updates, appstream:// links and
  .rpm/.flatpakref/.flatpakrepo files, a System Settings entry.
- Offer the Fedora release upgrade without a terminal.
- Compile QML to bytecode only: no dependency on the Qt private API.
* Fri Dec 11 2026 Project Ro-ASD - 1.2.4-1
- Add the Navigation1 session D-Bus interface for opening package details and search.
- Keep a single Ro-Store instance and raise the running window on a second launch.
- Show progress, sizes and dependencies on the app page; fix removals and installed list refresh.
* Thu Dec 10 2026 Project Ro-ASD - 1.2.3-1
- Load the store catalog from the R2 snapshot the Ro-ASD Beta channel serves.
- Drop the legacy repo.ro-asd.org and source entries from the bundled ro-asd.repo.
* Wed Dec 09 2026 Project Ro-ASD - 1.2.2-1
- Validate the Ro-ASD Beta source against the packages.ro-asd.org R2 channels.
- Sync the bundled ro-asd.repo with the ro-asd-repos package.
* Tue Dec 08 2026 Project Ro-ASD - 1.2.1-1
- Set explicit content heights for home screen layout sections.
* Tue Dec 08 2026 Project Ro-ASD - 1.2.0-1
- Redesign the home screen around system-themed discovery, search and app management.
- Bundle the Ro-Store brand mark in the application UI.
* Tue Dec 08 2026 Project Ro-ASD - 1.1.0-1
- Add settings to enable or disable configured RPM and Flatpak sources.
- Protect Fedora base repositories and verify system source changes.
- Show disabled Flatpak remotes and keep them out of browse and search results.
* Sat Nov 28 2026 Project Ro-ASD - 1.0.0-1
- Prepare the Fedora 44 release candidate.
