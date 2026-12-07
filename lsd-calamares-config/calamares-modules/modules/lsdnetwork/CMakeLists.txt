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
    lang/lsdnetwork_de.ts
    lang/lsdnetwork_es.ts
    lang/lsdnetwork_fr.ts
    lang/lsdnetwork_it.ts
    lang/lsdnetwork_pt.ts
    lang/lsdnetwork_pt_BR.ts
)

qt6_add_translation(LSDNETWORK_QM_FILES ${LSDNETWORK_TS_FILES})
add_custom_target(lsdnetwork_translations ALL DEPENDS ${LSDNETWORK_QM_FILES})
install(FILES ${LSDNETWORK_QM_FILES} DESTINATION "${LSDNETWORK_LANG_INSTALL_DIR}")
