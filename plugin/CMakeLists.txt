set(aiusagemonitor_SRCS
    aiusageplugin.cpp
    appinfo.cpp
    hubguard.cpp
    sharedsettings.cpp
    secretsmanager.cpp
    providerbackend.cpp
    openaicompatibleprovider.cpp
    openaiprovider.cpp
    azureopenaiprovider.cpp
    anthropicprovider.cpp
    googleprovider.cpp
    mistralprovider.cpp
    deepseekprovider.cpp
    groqprovider.cpp
    xaiprovider.cpp
    openrouterprovider.cpp
    togetherprovider.cpp
    cohereprovider.cpp
    googleveoprovider.cpp
    usagedatabase.cpp
    subscriptiontoolbackend.cpp
    claudecodemonitor.cpp
    codexclimonitor.cpp
    copilotmonitor.cpp
    opencodemonitor.cpp
    cursormonitor.cpp
    windsurfmonitor.cpp
    antigravitymonitor.cpp
    browsercookieextractor.cpp
    loofiserverprovider.cpp
    ollamaprovider.cpp
)

set(aiusagemonitor_HDRS
    aiusageplugin.h
    appinfo.h
    hubguard.h
    sharedsettings.h
    secretsmanager.h
    providerbackend.h
    openaicompatibleprovider.h
    openaiprovider.h
    azureopenaiprovider.h
    anthropicprovider.h
    googleprovider.h
    mistralprovider.h
    deepseekprovider.h
    groqprovider.h
    xaiprovider.h
    openrouterprovider.h
    togetherprovider.h
    cohereprovider.h
    googleveoprovider.h
    usagedatabase.h
    clipboardhelper.h
    subscriptiontoolbackend.h
    claudecodemonitor.h
    codexclimonitor.h
    copilotmonitor.h
    opencodemonitor.h
    cursormonitor.h
    windsurfmonitor.h
    antigravitymonitor.h
    browsercookieextractor.h
    loofiserverprovider.h
    ollamaprovider.h
)

add_library(aiusagemonitorplugin SHARED
    ${aiusagemonitor_SRCS}
    ${aiusagemonitor_HDRS}
    resources.qrc
)

add_custom_command(TARGET aiusagemonitorplugin PRE_BUILD
    COMMAND bash "${CMAKE_SOURCE_DIR}/scripts/check_embedded_schema.sh"
    COMMENT "Checking embedded main.xml matches packaged main.xml"
    VERBATIM
)

target_compile_definitions(aiusagemonitorplugin
    PRIVATE AIUSAGE_MONITOR_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(aiusagemonitorplugin
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Network
    Qt6::Sql
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::ConfigQml
    KF6::Wallet
    KF6::Notifications
    KF6::I18n
)

install(TARGETS aiusagemonitorplugin DESTINATION ${KDE_INSTALL_QMLDIR}/com/github/loofi/aiusagemonitor)
install(FILES qmldir DESTINATION ${KDE_INSTALL_QMLDIR}/com/github/loofi/aiusagemonitor)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
