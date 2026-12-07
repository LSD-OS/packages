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
find_package(KF6 REQUIRED COMPONENTS CoreAddons)
find_package(Calamares REQUIRED)

add_subdirectory(modules/lsdnetwork)
