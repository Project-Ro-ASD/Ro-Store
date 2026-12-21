cmake_minimum_required(VERSION 3.21)

project(RoStore
    VERSION 1.5.1
    DESCRIPTION "Ro-ASD application store"
    HOMEPAGE_URL "https://github.com/Project-Ro-ASD/Ro-Store"
    LANGUAGES CXX
)

# Ro-Store Linux/Fedora sistem paketleme düzenini kullanır.
# Kullanıcı açıkça farklı bir prefix vermediyse /usr kullan.
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(
        CMAKE_INSTALL_PREFIX
        "/usr"
        CACHE PATH
        "Install path prefix"
        FORCE
    )
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Core Quick Network DBus Widgets)
find_package(AppStreamQt QUIET)
find_package(KF6Notifications REQUIRED)

qt_standard_project_setup()

qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

qt_add_executable(ro-store
    src/main.cpp
    src/AppDisplayName.h
    src/TrayController.h
    src/TrayController.cpp
    src/Notifier.h
    src/Notifier.cpp
    src/CatalogModel.h
    src/CatalogModel.cpp
    src/CatalogText.h
    src/FedoraPackageModel.h
    src/FedoraPackageModel.cpp
    src/UnifiedCatalogModel.h
    src/UnifiedCatalogModel.cpp
    src/AppStreamHelpers.h
    src/UnifiedCatalogFeeder.h
    src/UnifiedCatalogFeeder.cpp
    src/InstalledRpmModel.h
    src/InstalledRpmModel.cpp
    src/SoftwareHistoryModel.h
    src/SoftwareHistoryModel.cpp
    src/SystemUpdateModel.h
    src/SystemUpdateModel.cpp
    src/SystemUpdateCache.h
    src/SystemUpdateCache.cpp
    src/SystemOfflineUpgrade.h
    src/SystemOfflineUpgrade.cpp
    src/OfflineStatus.h
    src/SystemReleaseUpgrade.h
    src/SystemReleaseUpgrade.cpp
    src/ReleaseUpgradePolicy.h
    src/ReleaseUpgradePolicy.cpp
    src/flatpak/FlatpakManager.h
    src/flatpak/FlatpakManager.cpp
    src/PackageStatus.h
    src/PackageStatus.cpp
    src/packages/PackageTransaction.h
    src/packages/PackageTransaction.cpp
    src/packages/PackageTransactionModel.h
    src/packages/PackageTransactionModel.cpp
    src/packages/PackageTransactionManager.h
    src/packages/PackageTransactionManager.cpp
    src/packages/TransferEstimate.h
    src/packages/TransferEstimate.cpp
    src/packages/RpmProgress.h
    src/packages/TransferEstimator.h
    src/packages/TransferEstimator.cpp
    src/AppLauncher.h
    src/AppLauncher.cpp
    src/SystemFontMonitor.h
    src/SystemIconMonitor.h
    src/sources/SourceManager.h
    src/sources/SourceManager.cpp
    src/packages/backends/Dnf5Backend.h
    src/packages/backends/Dnf5Backend.cpp
    src/navigation/NavigationRules.h
    src/navigation/NavigationService.h
    src/navigation/NavigationService.cpp
    src/navigation/PackageLookup.h
    src/navigation/PackageLookup.cpp
    src/navigation/LinkRouter.h
    src/navigation/LinkRouter.cpp
    src/OfflineOutcome.h
    src/OfflineOutcome.cpp
    src/UpdateWatcher.h
    src/UpdateWatcher.cpp
    src/FirmwareManager.h
    src/FirmwareManager.cpp
    src/firstboot/Firstboot.h
    src/firstboot/Firstboot.cpp
    src/firstboot/FirstbootStatus.h
    src/firstboot/FirstbootStatus.cpp
    src/firstboot/FirstbootSession.h
    src/firstboot/FirstbootSession.cpp
    src/firstboot/DefaultApps.h
    src/firstboot/DefaultApps.cpp
)

# İlk açılış uygulama kurulumu (root servis, Plasma Setup Tercihler sayfasının seçimi).
qt_add_executable(ro-store-firstboot
    src/firstboot/Firstboot.h
    src/firstboot/Firstboot.cpp
    src/firstboot/FirstbootInstaller.h
    src/firstboot/FirstbootInstaller.cpp
    src/firstboot/FirstbootServiceMain.cpp
)
target_include_directories(ro-store-firstboot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(ro-store-firstboot PRIVATE Qt6::Core)

qt_add_executable(ro-store-repo-helper
    src/helpers/RepoHelper.cpp
)

qt_add_resources(
    ro-store-repo-helper
    "repository_payload"

    PREFIX
        "/repository"

    BASE
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/repository"

    FILES
        packaging/repository/ro-asd.repo
        packaging/repository/RPM-GPG-KEY-ro-asd
        packaging/repository/REPODATA-GPG-KEY-ro-asd
)

target_link_libraries(
    ro-store-repo-helper
    PRIVATE
        Qt6::Core
)

# Ro-Theme token tekilleri: Ro-Theme kurulu olmayan sistemlerde de çalışsın diye
# dist/qml/RoTokens.qml kopyası uygulamayla gelir (rehber 02). Elle düzenlenmez.
set_source_files_properties(qml/theme/RoTokens.qml qml/theme/RoMix.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(ro-store
    URI RoStore
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/pages/HomePage.qml
        qml/pages/AppDetailPage.qml
        qml/pages/DownloadsPage.qml
        qml/pages/FedoraCatalogPage.qml
        qml/pages/UnifiedSearchPage.qml
        qml/pages/ExplorePage.qml
        qml/pages/SystemUpdatesPage.qml
        qml/pages/FlatpakPage.qml
        qml/pages/InstalledSoftwarePage.qml
        qml/pages/SoftwareHistoryPage.qml
        qml/pages/SourceSettingsPage.qml
        qml/pages/SettingsPage.qml
        qml/pages/FlatpakDetailPage.qml
        qml/components/AppCard.qml
        qml/components/ThemeMetrics.qml
        qml/components/ThemedActionButton.qml
        qml/components/ThemedIconButton.qml
        qml/components/KeyboardActionButton.qml
        qml/components/FlatpakScreenshotViewer.qml
        qml/components/FlatpakOperationPanel.qml
        qml/components/DownloadQueueCard.qml
        qml/components/FirstbootCard.qml
        qml/components/SidebarNav.qml
        qml/components/ProgressRing.qml
        qml/components/AppTile.qml
        qml/components/AppStrip.qml
        qml/components/ReleaseAnnouncement.qml
        qml/components/ThemePalette.qml
        qml/components/AppIconFrame.qml
        qml/components/Tag.qml
        qml/components/FactBox.qml
        qml/components/NoteBox.qml
        qml/components/CardFrame.qml
        qml/components/SourcePicker.qml
        qml/components/SourceRow.qml
        qml/components/InfoPanel.qml
        qml/components/ScreenshotGallery.qml
        qml/components/DetailScaffold.qml
        qml/components/AppPreviewDrawer.qml
        qml/theme/RoTokens.qml
        qml/theme/RoMix.qml
)

# qmlcachegen yalnız bayt kodu üretsin: C++'a derlenen QML, Qt'nin sürüme bağlı özel
# API'sine (libQt6Qml.so.6(Qt_6.x_PRIVATE_API)) bağ yaratır ve Fedora Qt'yi yükseltince
# paket kurulamaz hale gelir. ro-ScreenShot ile aynı çözüm.
set_target_properties(ro-store PROPERTIES QT_QMLCACHEGEN_ARGUMENTS "--only-bytecode")

qt_add_resources(ro-store "branding"
    PREFIX "/branding"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    FILES assets/ro-store.svg
)

target_link_libraries(ro-store
    PRIVATE
        Qt6::Core
        Qt6::Quick
        Qt6::Network
        Qt6::DBus
        Qt6::Widgets
        KF6::Notifications
)

# Ağ isteklerinde dürüst istemci kimliği (User-Agent) için.
target_compile_definitions(ro-store PRIVATE RO_STORE_VERSION="${PROJECT_VERSION}")

if(TARGET AppStreamQt::AppStreamQt)
    target_link_libraries(ro-store PRIVATE AppStreamQt::AppStreamQt)
    target_compile_definitions(ro-store PRIVATE RO_STORE_HAS_APPSTREAM=1)
elseif(TARGET AppStreamQt)
    target_link_libraries(ro-store PRIVATE AppStreamQt)
    target_compile_definitions(ro-store PRIVATE RO_STORE_HAS_APPSTREAM=1)
else()
    message(STATUS "AppStreamQt unavailable: Fedora RPM fallback only")
endif()

target_include_directories(ro-store
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

include(GNUInstallDirs)

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/org.projectro.RoStore.desktop.in
    ${CMAKE_CURRENT_BINARY_DIR}/org.projectro.RoStore.desktop
    @ONLY
)

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/org.projectro.RoStore.metainfo.xml.in
    ${CMAKE_CURRENT_BINARY_DIR}/org.projectro.RoStore.metainfo.xml
    @ONLY
)

install(TARGETS ro-store
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(
    TARGETS ro-store-repo-helper ro-store-firstboot
    RUNTIME DESTINATION
        ${CMAKE_INSTALL_LIBEXECDIR}/ro-store
)

# Plasma Setup Tercihler sayfasının okuduğu katalog ve simgeleri (sözleşme v1).
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/firstboot/catalog-v1.json
    DESTINATION ${CMAKE_INSTALL_DATADIR}/ro-store/firstboot
)
install(DIRECTORY
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/firstboot/icons
    DESTINATION ${CMAKE_INSTALL_DATADIR}/ro-store/firstboot
)
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemd/ro-store-firstboot.path
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemd/ro-store-firstboot.service
    DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/system
)
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemd/80-ro-store-system.preset
    DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/system-preset
    RENAME 80-ro-store.preset
)

install(
    FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/packaging/polkit/org.projectro.RoStore.repository.policy
    DESTINATION
        ${CMAKE_INSTALL_DATADIR}/polkit-1/actions
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/org.projectro.RoStore.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)

# Sistem Ayarları > Sistem Yönetimi > Yazılım Güncelleme (Discover'ın kcm_updates sayfası yerine).
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemsettings/org.projectro.RoStore.updates.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/plasma/systemsettings/externalmodules
)

# Günlük güncelleme denetimi (systemd kullanıcı zamanlayıcısı); preset ile varsayılan açık.
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemd/ro-store-update-check.service
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemd/ro-store-update-check.timer
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemd/ro-store-firstboot-notify.service
    DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/user
)

install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemd/80-ro-store.preset
    DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/user-preset
)

install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/org.projectro.RoStore.notifyrc
    DESTINATION ${CMAKE_INSTALL_DATADIR}/knotifications6
)

install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/ro-store.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/org.projectro.RoStore.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo
)

# Navigation1 oturum D-Bus aktivasyonu: Ro-Store kapalıyken gelen gezinme isteği uygulamayı açar.
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/org.projectro.RoStore.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/org.projectro.RoStore.service
    @ONLY
)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/org.projectro.RoStore.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services
)

set(CPACK_GENERATOR "RPM")

set(CPACK_PACKAGE_NAME "ro-store")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VENDOR "Project Ro-ASD")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Ro-ASD application store")
set(CPACK_PACKAGE_DESCRIPTION
    "Ro-Store is the graphical application store for Ro-ASD. It allows users to browse, install, update, remove and launch applications distributed through Ro-ASD repositories."
)
set(CPACK_PACKAGE_HOMEPAGE_URL "${PROJECT_HOMEPAGE_URL}")

set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-or-later")
set(CPACK_RPM_PACKAGE_DESCRIPTION "${CPACK_PACKAGE_DESCRIPTION}")
set(CPACK_RPM_PACKAGE_GROUP "Applications/System")
set(CPACK_RPM_PACKAGE_URL "${PROJECT_HOMEPAGE_URL}")
set(RO_STORE_RPM_RELEASE "1" CACHE STRING "RPM release number")
set(CPACK_RPM_PACKAGE_RELEASE "${RO_STORE_RPM_RELEASE}")
set(CPACK_RPM_PACKAGE_RELEASE_DIST ON)
set(CPACK_RPM_PACKAGE_AUTOREQ ON)
set(CPACK_RPM_PACKAGE_AUTOPROV ON)

# Ro-Store package transactions use the DNF5 daemon over D-Bus.
# The cancellable download worker invokes /usr/bin/dnf5 download.
# Fedora provides that subcommand directly in dnf5, not dnf5-plugins.
set(CPACK_RPM_PACKAGE_REQUIRES "dnf5, dnf5-command(download), dnf5daemon-server, dnf5daemon-server-polkit, polkit, kf6-kirigami, kf6-knotifications")

set(CPACK_RPM_FILE_NAME "RPM-DEFAULT")

include(CPack)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(ro-store-flatpak-backend-test
        tests/flatpak/test_backend.cpp
        tests/flatpak/TestBackend.h
        tests/flatpak/FakeCoordinator.h
        src/flatpak/FlatpakManager.cpp
        src/flatpak/FlatpakManager.h
    )
    target_include_directories(ro-store-flatpak-backend-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(ro-store-flatpak-backend-test PRIVATE
        RO_STORE_TEST_FIXTURE_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests/flatpak/fake_flatpak.py")
    target_link_libraries(ro-store-flatpak-backend-test PRIVATE Qt6::Core Qt6::Network Qt6::Test)
    add_test(NAME flatpak-backend COMMAND ro-store-flatpak-backend-test)

    # Kullanıcıya görünen ad: uygulama içi ad, masaüstü dosyası ve AppStream aynı.
    qt_add_executable(ro-store-display-name-test
        tests/app/test_display_name.cpp
        src/AppDisplayName.h
    )
    target_include_directories(ro-store-display-name-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(ro-store-display-name-test PRIVATE
        RO_STORE_TEST_DESKTOP_FILE="${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/org.projectro.RoStore.desktop.in"
        RO_STORE_TEST_METAINFO_FILE="${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/org.projectro.RoStore.metainfo.xml.in")
    target_link_libraries(ro-store-display-name-test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME display-name COMMAND ro-store-display-name-test)

    # Ro-ASD kataloğu metinleri sistem diline göre (uygulama adlandırma v1).
    qt_add_executable(ro-store-catalog-text-test
        tests/catalog/test_text.cpp
        src/CatalogText.h
    )
    target_include_directories(ro-store-catalog-text-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ro-store-catalog-text-test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME catalog-text COMMAND ro-store-catalog-text-test)

    qt_add_executable(ro-store-catalog-cache-test
        tests/catalog/test_cache.cpp
        src/CatalogModel.cpp
        src/CatalogModel.h
    )
    target_include_directories(ro-store-catalog-cache-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ro-store-catalog-cache-test PRIVATE Qt6::Core Qt6::Network Qt6::Test)
    add_test(NAME catalog-cache COMMAND ro-store-catalog-cache-test)

    qt_add_executable(ro-store-release-upgrade-test
        tests/release/test_release_upgrade.cpp
        src/ReleaseUpgradePolicy.cpp
        src/ReleaseUpgradePolicy.h
        src/CatalogModel.cpp
        src/CatalogModel.h
    )
    target_include_directories(ro-store-release-upgrade-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ro-store-release-upgrade-test PRIVATE Qt6::Core Qt6::Network Qt6::Test)
    add_test(NAME release-upgrade COMMAND ro-store-release-upgrade-test)

    qt_add_executable(ro-store-unified-catalog-test
        tests/catalog/test_unified.cpp
        src/UnifiedCatalogModel.cpp
        src/UnifiedCatalogModel.h
    )
    target_include_directories(ro-store-unified-catalog-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ro-store-unified-catalog-test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME unified-catalog COMMAND ro-store-unified-catalog-test)

    qt_add_executable(ro-store-source-settings-test
        tests/sources/test_repository_settings.cpp
        src/sources/SourceManager.cpp
        src/sources/SourceManager.h
    )
    target_include_directories(ro-store-source-settings-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(ro-store-source-settings-test PRIVATE
        RO_STORE_TEST_DNF_FIXTURE_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests/sources/fake_dnf5.py"
        RO_STORE_TEST_BUNDLED_REPO_PATH="${CMAKE_CURRENT_SOURCE_DIR}/packaging/repository/ro-asd.repo")
    target_link_libraries(ro-store-source-settings-test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME source-settings COMMAND ro-store-source-settings-test)

    qt_add_executable(ro-store-transfer-estimate-test
        tests/packages/test_transfer_estimate.cpp
        src/packages/TransferEstimate.cpp
        src/packages/TransferEstimate.h
    )
    target_include_directories(ro-store-transfer-estimate-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ro-store-transfer-estimate-test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME transfer-estimate COMMAND ro-store-transfer-estimate-test)

    qt_add_executable(ro-store-rpm-progress-test
        tests/packages/test_rpm_progress.cpp
        src/packages/RpmProgress.h
    )
    target_include_directories(ro-store-rpm-progress-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ro-store-rpm-progress-test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME rpm-progress COMMAND ro-store-rpm-progress-test)

    # Discover devri: dış bağlantı (appstream://, .rpm, .flatpakref) ve fwupd JSON ayrıştırma.
    qt_add_executable(ro-store-links-test
        tests/links/test_links.cpp
        src/navigation/LinkRouter.cpp
        src/navigation/LinkRouter.h
        src/navigation/NavigationRules.h
        src/navigation/NavigationService.cpp
        src/navigation/NavigationService.h
        src/navigation/PackageLookup.cpp
        src/navigation/PackageLookup.h
        src/FirmwareManager.cpp
        src/FirmwareManager.h
    )
    target_include_directories(ro-store-links-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(ro-store-links-test PRIVATE Qt6::Core Qt6::DBus Qt6::Test)
    add_test(NAME links COMMAND ro-store-links-test)

    # Navigation1: özel bir oturum veriyolunda gerçek D-Bus çağrılarıyla sınanır.
    qt_add_executable(ro-store-navigation-test
        tests/navigation/test_navigation.cpp
        src/navigation/NavigationRules.h
        src/navigation/NavigationService.cpp
        src/navigation/NavigationService.h
        src/navigation/PackageLookup.cpp
        src/navigation/PackageLookup.h
    )
    target_include_directories(ro-store-navigation-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(ro-store-navigation-test PRIVATE
        RO_STORE_TEST_FAKE_DNF="${CMAKE_CURRENT_SOURCE_DIR}/tests/navigation/fake_dnf5.py"
        RO_STORE_TEST_FAKE_RPM="${CMAKE_CURRENT_SOURCE_DIR}/tests/navigation/fake_rpm.py"
        RO_STORE_TEST_INTROSPECTION="${CMAKE_CURRENT_SOURCE_DIR}/docs/navigation/org.projectro.RoStore.Navigation1.xml")
    target_link_libraries(ro-store-navigation-test PRIVATE Qt6::Core Qt6::DBus Qt6::Test)
    qt_add_executable(ro-store-firstboot-test
        tests/firstboot/test_firstboot.cpp
        src/firstboot/Firstboot.cpp
        src/firstboot/FirstbootInstaller.cpp
        src/firstboot/FirstbootStatus.cpp
        src/firstboot/DefaultApps.cpp
    )
    target_include_directories(ro-store-firstboot-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(ro-store-firstboot-test PRIVATE
        RO_STORE_TEST_CATALOG="${CMAKE_CURRENT_SOURCE_DIR}/packaging/firstboot/catalog-v1.json"
        RO_STORE_TEST_UNITS="${CMAKE_CURRENT_SOURCE_DIR}/packaging/systemd")
    target_link_libraries(ro-store-firstboot-test PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME firstboot COMMAND ro-store-firstboot-test)

    find_program(RO_STORE_DBUS_RUN_SESSION dbus-run-session)
    if(RO_STORE_DBUS_RUN_SESSION)
        add_test(NAME navigation
            COMMAND ${RO_STORE_DBUS_RUN_SESSION} -- $<TARGET_FILE:ro-store-navigation-test>)
    else()
        add_test(NAME navigation COMMAND ro-store-navigation-test)
    endif()
endif()
