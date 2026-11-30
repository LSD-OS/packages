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
