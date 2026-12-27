find_package(PkgConfig REQUIRED)
pkg_check_modules(ALPM REQUIRED IMPORTED_TARGET libalpm)

calamares_add_plugin(lsdpackages
    TYPE viewmodule
    EXPORT_MACRO PLUGINDLLEXPORT_PRO
    NO_CONFIG
    SOURCES
        PackageRepository.cpp
        PackageTableModel.cpp
        PackagesPage.cpp
        PackagesViewStep.cpp
    LINK_PRIVATE_LIBRARIES
        calamares
        calamaresui
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        PkgConfig::ALPM
)

set(LSDPACKAGES_LANG_INSTALL_DIR "${CMAKE_INSTALL_DATADIR}/calamares/lsdpackages/lang")
target_compile_definitions(${lsdpackages_TARGET}
    PRIVATE
        LSDPACKAGES_LANG_DIR="${CMAKE_INSTALL_FULL_DATADIR}/calamares/lsdpackages/lang"
)

set(LSDPACKAGES_TS_FILES
    lsdpackages_ar.ts
    lsdpackages_cs.ts
    lsdpackages_de.ts
    lsdpackages_es.ts
    lsdpackages_fr.ts
    lsdpackages_hu.ts
    lsdpackages_it.ts
    lsdpackages_ja.ts
    lsdpackages_ko.ts
    lsdpackages_nl.ts
    lsdpackages_pl.ts
    lsdpackages_pt.ts
    lsdpackages_pt_BR.ts
    lsdpackages_ro.ts
    lsdpackages_ru.ts
    lsdpackages_sv.ts
    lsdpackages_tr.ts
    lsdpackages_uk.ts
    lsdpackages_zh_CN.ts
    lsdpackages_zh_TW.ts
)

qt6_add_translation(LSDPACKAGES_QM_FILES ${LSDPACKAGES_TS_FILES})
add_custom_target(lsdpackages_translations ALL DEPENDS ${LSDPACKAGES_QM_FILES})
install(FILES ${LSDPACKAGES_QM_FILES} DESTINATION "${LSDPACKAGES_LANG_INSTALL_DIR}")
