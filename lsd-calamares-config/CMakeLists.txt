cmake_minimum_required(VERSION 3.16)
project(lsd-calamares-modules LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(ECM REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${CMAKE_MODULE_PATH})

include(GNUInstallDirs)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network LinguistTools)
# Required by upstream CalamaresTargets.cmake link interface (Calamares::calamares -> KF6::CoreAddons)
find_package(KF6 REQUIRED COMPONENTS CoreAddons)
find_package(Calamares REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(ALPM REQUIRED IMPORTED_TARGET libalpm)

add_subdirectory(lsdnetwork)
add_subdirectory(lsdpackages)
