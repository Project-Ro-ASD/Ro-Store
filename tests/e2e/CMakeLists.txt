cmake_minimum_required(VERSION 3.21)
project(RoStoreE2E LANGUAGES CXX)

# Bağımsız e2e projesi: kök CMakeLists.txt'ye bağlı değildir; ihtiyaç duyduğu
# src/ dosyalarını doğrudan derler. Yalnız C++ çekirdeği hedeflenir (QML yok).
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network DBus Test)
find_package(AppStreamQt QUIET)

set(RS_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../src)

set(CORE_SOURCES
    ${RS_SRC}/FedoraPackageModel.cpp
    ${RS_SRC}/InstalledRpmModel.cpp
    ${RS_SRC}/SoftwareHistoryModel.cpp
    ${RS_SRC}/SystemUpdateModel.cpp
    ${RS_SRC}/flatpak/FlatpakManager.cpp
    ${RS_SRC}/packages/PackageTransaction.cpp
    ${RS_SRC}/packages/PackageTransactionModel.cpp
    ${RS_SRC}/packages/PackageTransactionManager.cpp
    ${RS_SRC}/packages/backends/Dnf5Backend.cpp
)
# Diğer ajan TransferEstimate'i yazdıysa e2e de doğrular.
if(EXISTS ${RS_SRC}/packages/TransferEstimate.cpp)
    list(APPEND CORE_SOURCES ${RS_SRC}/packages/TransferEstimate.cpp)
endif()

add_library(ro_store_core STATIC ${CORE_SOURCES})
target_include_directories(ro_store_core PUBLIC ${RS_SRC})
target_link_libraries(ro_store_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::DBus)
if(TARGET AppStreamQt::AppStreamQt)
    target_link_libraries(ro_store_core PUBLIC AppStreamQt::AppStreamQt)
    target_compile_definitions(ro_store_core PUBLIC RO_STORE_HAS_APPSTREAM=1)
elseif(TARGET AppStreamQt)
    target_link_libraries(ro_store_core PUBLIC AppStreamQt)
    target_compile_definitions(ro_store_core PUBLIC RO_STORE_HAS_APPSTREAM=1)
endif()

# FedoraPackageModel.cpp 'releasesPlain()' range-for'u Fedora 44 AppStreamQt ile
# derlenmeyebilir; bkz. appstream_compat.h (yalnız e2e derlemesi için).
if(TARGET AppStreamQt::AppStreamQt OR TARGET AppStreamQt)
    if(EXISTS /usr/include/AppStreamQt/release-list.h)
        target_compile_options(ro_store_core PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/appstream_compat.h)
    endif()
endif()

foreach(t online offline)
    add_executable(e2e-${t} test_${t}.cpp)
    target_link_libraries(e2e-${t} PRIVATE ro_store_core Qt6::Test)
endforeach()
