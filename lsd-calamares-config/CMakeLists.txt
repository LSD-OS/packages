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

calamares_add_plugin(lsdnetwork
    TYPE viewmodule
    EXPORT_MACRO PLUGINDLLEXPORT_PRO
    NO_CONFIG
    SOURCES
        NetworkPage.cpp
        NetworkViewStep.cpp
    LINK_PRIVATE_LIBRARIES
        calamares
        calamaresui
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
)

set(LSDNETWORK_LANG_INSTALL_DIR "${CMAKE_INSTALL_DATADIR}/calamares/lsdnetwork/lang")
target_compile_definitions(${lsdnetwork_TARGET}
    PRIVATE
        LSDNETWORK_LANG_DIR="${CMAKE_INSTALL_FULL_DATADIR}/calamares/lsdnetwork/lang"
)

set(LSDNETWORK_TS_FILES
    lsdnetwork_de.ts
    lsdnetwork_es.ts
    lsdnetwork_fr.ts
    lsdnetwork_it.ts
    lsdnetwork_pt.ts
    lsdnetwork_pt_BR.ts
)

qt6_add_translation(LSDNETWORK_QM_FILES ${LSDNETWORK_TS_FILES})
add_custom_target(lsdnetwork_translations ALL DEPENDS ${LSDNETWORK_QM_FILES})
install(FILES ${LSDNETWORK_QM_FILES} DESTINATION "${LSDNETWORK_LANG_INSTALL_DIR}")
