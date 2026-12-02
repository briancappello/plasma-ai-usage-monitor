set(TEST_USAGE_DB_SRC
    ${CMAKE_SOURCE_DIR}/plugin/usagedatabase.cpp
)

set(TEST_PROVIDER_SRC
    ${CMAKE_SOURCE_DIR}/plugin/providerbackend.cpp
    ${CMAKE_SOURCE_DIR}/plugin/openaicompatibleprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/openaiprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/azureopenaiprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/anthropicprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/cohereprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/deepseekprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/googleprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/googleveoprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/groqprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/loofiserverprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/mistralprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/openrouterprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/togetherprovider.cpp
    ${CMAKE_SOURCE_DIR}/plugin/xaiprovider.cpp
)

set(TEST_SUBSCRIPTION_SRC
    ${CMAKE_SOURCE_DIR}/plugin/subscriptiontoolbackend.cpp
    ${CMAKE_SOURCE_DIR}/plugin/claudecodemonitor.cpp
    ${CMAKE_SOURCE_DIR}/plugin/codexclimonitor.cpp
    ${CMAKE_SOURCE_DIR}/plugin/copilotmonitor.cpp
    ${CMAKE_SOURCE_DIR}/plugin/opencodemonitor.cpp
    ${CMAKE_SOURCE_DIR}/plugin/antigravitymonitor.cpp
)

set(TEST_PROVIDER_BACKEND_ONLY_SRC
    ${CMAKE_SOURCE_DIR}/plugin/providerbackend.cpp
)

set(TEST_SUBTOOL_ONLY_SRC
    ${CMAKE_SOURCE_DIR}/plugin/subscriptiontoolbackend.cpp
)

# --- UsageDatabase series test ---
add_executable(test_usagedatabase_series
    test_usagedatabase_series.cpp
    ${TEST_USAGE_DB_SRC}
)

target_include_directories(test_usagedatabase_series
    PRIVATE ${CMAKE_SOURCE_DIR}/plugin
)

target_link_libraries(test_usagedatabase_series
    PRIVATE Qt6::Core Qt6::Test Qt6::Sql
)

add_test(NAME usagedatabase_series COMMAND test_usagedatabase_series)

# --- History mapping regression test ---
add_executable(test_history_mapping_regression
    test_history_mapping_regression.cpp
    ${TEST_USAGE_DB_SRC}
)

target_include_directories(test_history_mapping_regression
    PRIVATE ${CMAKE_SOURCE_DIR}/plugin
)

target_link_libraries(test_history_mapping_regression
    PRIVATE Qt6::Core Qt6::Test Qt6::Sql
)

add_test(NAME history_mapping_regression COMMAND test_history_mapping_regression)

# --- Providers mocked HTTP test (from remote) ---
add_executable(test_providers_mocked_http
    test_providers_mocked_http.cpp
    ${TEST_PROVIDER_SRC}
)

target_include_directories(test_providers_mocked_http
    PRIVATE ${CMAKE_SOURCE_DIR}/plugin
)

target_link_libraries(test_providers_mocked_http
    PRIVATE Qt6::Core Qt6::Test Qt6::Network KF6::I18n
)

add_test(NAME providers_mocked_http COMMAND test_providers_mocked_http)

# --- Subscription tools test (from remote) ---
add_executable(test_subscription_tools
    test_subscription_tools.cpp
    ${TEST_SUBSCRIPTION_SRC}
)

target_include_directories(test_subscription_tools
    PRIVATE ${CMAKE_SOURCE_DIR}/plugin
)

target_link_libraries(test_subscription_tools
    PRIVATE Qt6::Core Qt6::Test Qt6::Network Qt6::Qml KF6::I18n
)

add_test(NAME subscription_tools COMMAND test_subscription_tools)

# --- ProviderBackend unit test ---
add_executable(test_providerbackend
    test_providerbackend.cpp
    ${TEST_PROVIDER_BACKEND_ONLY_SRC}
)

target_include_directories(test_providerbackend
    PRIVATE ${CMAKE_SOURCE_DIR}/plugin
)

target_link_libraries(test_providerbackend
    PRIVATE Qt6::Core Qt6::Test Qt6::Network
)

add_test(NAME providerbackend COMMAND test_providerbackend)

# --- SubscriptionToolBackend unit test ---
add_executable(test_subscriptiontoolbackend
    test_subscriptiontoolbackend.cpp
    ${TEST_SUBTOOL_ONLY_SRC}
)

target_include_directories(test_subscriptiontoolbackend
    PRIVATE ${CMAKE_SOURCE_DIR}/plugin
)

target_link_libraries(test_subscriptiontoolbackend
    PRIVATE Qt6::Core Qt6::Test Qt6::Network
)

add_test(NAME subscriptiontoolbackend COMMAND test_subscriptiontoolbackend)

# --- ResilientNetworkAccessManager regression test ---
add_executable(test_resilientnetworkaccessmanager
    test_resilientnetworkaccessmanager.cpp
)

target_include_directories(test_resilientnetworkaccessmanager
    PRIVATE ${CMAKE_SOURCE_DIR}/plugin
)

target_link_libraries(test_resilientnetworkaccessmanager
    PRIVATE Qt6::Core Qt6::Test Qt6::Network
)

add_test(NAME resilientnetworkaccessmanager COMMAND test_resilientnetworkaccessmanager)


# --- UsageDatabase extended test ---
add_executable(test_usagedatabase_extended
    test_usagedatabase_extended.cpp
    ${TEST_USAGE_DB_SRC}
)

target_include_directories(test_usagedatabase_extended
    PRIVATE ${CMAKE_SOURCE_DIR}/plugin
)

target_link_libraries(test_usagedatabase_extended
    PRIVATE Qt6::Core Qt6::Test Qt6::Sql
)

add_test(NAME usagedatabase_extended COMMAND test_usagedatabase_extended)

# --- Script-based tests ---
add_test(NAME embedded_schema_sync COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/check_embedded_schema.sh)
add_test(NAME version_consistency COMMAND ${CMAKE_SOURCE_DIR}/scripts/check_version_consistency.sh)
add_test(NAME no_hardcoded_versions COMMAND ${CMAKE_SOURCE_DIR}/scripts/check_no_hardcoded_versions.sh)
add_test(NAME plasma_reload COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/test_reload_plasma.sh)
add_test(NAME staged_settings COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/check_staged_settings.sh)
add_test(NAME no_hub_in_config COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/check_no_hub_in_config.sh)
add_test(NAME panel_defaults COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/check_panel_defaults.sh)
add_test(NAME remove_user_plasmoid COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/test_remove_user_local_plasmoid.sh)

# --- HubGuard unit test ---
add_executable(test_hubguard
    test_hubguard.cpp
    ${CMAKE_SOURCE_DIR}/plugin/hubguard.cpp
)
target_compile_definitions(test_hubguard
    PRIVATE SOURCE_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)
target_include_directories(test_hubguard PRIVATE ${CMAKE_SOURCE_DIR}/plugin)
target_link_libraries(test_hubguard PRIVATE Qt6::Core Qt6::Test)
add_test(NAME hubguard COMMAND test_hubguard)

# --- SharedSettings + SettingsMirror unit test ---
add_executable(test_sharedsettings
    test_sharedsettings.cpp
    ${CMAKE_SOURCE_DIR}/plugin/sharedsettings.cpp
    ${CMAKE_SOURCE_DIR}/plugin/resources.qrc
)
target_compile_definitions(test_sharedsettings
    PRIVATE SOURCE_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)
target_include_directories(test_sharedsettings PRIVATE ${CMAKE_SOURCE_DIR}/plugin)
target_link_libraries(test_sharedsettings
    PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Test KF6::ConfigCore KF6::ConfigGui KF6::ConfigQml
)
add_test(NAME sharedsettings COMMAND test_sharedsettings)
set_tests_properties(sharedsettings PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# --- Antigravity CLI monitor unit test ---
add_executable(test_antigravitymonitor
    test_antigravitymonitor.cpp
    ${CMAKE_SOURCE_DIR}/plugin/subscriptiontoolbackend.cpp
    ${CMAKE_SOURCE_DIR}/plugin/antigravitymonitor.cpp
)
target_include_directories(test_antigravitymonitor PRIVATE ${CMAKE_SOURCE_DIR}/plugin)
target_link_libraries(test_antigravitymonitor PRIVATE Qt6::Core Qt6::Test Qt6::Network KF6::I18n)
add_test(NAME antigravitymonitor COMMAND test_antigravitymonitor)

# --- Browser cookie extraction regression test ---
add_executable(test_browsercookieextractor
    test_browsercookieextractor.cpp
    ${CMAKE_SOURCE_DIR}/plugin/browsercookieextractor.cpp
)
target_include_directories(test_browsercookieextractor PRIVATE ${CMAKE_SOURCE_DIR}/plugin)
target_link_libraries(test_browsercookieextractor PRIVATE Qt6::Core Qt6::Test Qt6::Sql)
add_test(NAME browsercookieextractor COMMAND test_browsercookieextractor)

find_program(QMLTESTRUNNER NAMES qmltestrunner6 qmltestrunner HINTS /usr/lib/qt6/bin /usr/lib64/qt6/bin)
if(QMLTESTRUNNER)
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/qml/com/github/loofi/aiusagemonitor/qmldir"
        CONTENT "module com.github.loofi.aiusagemonitor\nplugin aiusagemonitorplugin $<TARGET_FILE_DIR:aiusagemonitorplugin>\n")
    set(QML_TEST_ENV
        "QT_QPA_PLATFORM=offscreen"
        "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/test_xdg_config"
        "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/test_xdg_data"
    )
    add_test(NAME compact_chart COMMAND ${QMLTESTRUNNER} -import ${CMAKE_CURRENT_BINARY_DIR}/qml
        -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_compactchart.qml)
    set_tests_properties(compact_chart PROPERTIES ENVIRONMENT "${QML_TEST_ENV}")
    add_test(NAME hub_singleton COMMAND ${QMLTESTRUNNER} -import ${CMAKE_CURRENT_BINARY_DIR}/qml
        -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_hub.qml)
    set_tests_properties(hub_singleton PROPERTIES ENVIRONMENT "${QML_TEST_ENV}")
    add_test(NAME config_general COMMAND ${QMLTESTRUNNER} -import ${CMAKE_CURRENT_BINARY_DIR}/qml
        -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_configgeneral.qml)
    set_tests_properties(config_general PROPERTIES ENVIRONMENT "${QML_TEST_ENV}")
    add_test(NAME notification_gate COMMAND ${QMLTESTRUNNER} -import ${CMAKE_CURRENT_BINARY_DIR}/qml
        -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_notificationgate.qml)
    set_tests_properties(notification_gate PROPERTIES ENVIRONMENT "${QML_TEST_ENV}")
else()
    message(WARNING "qmltestrunner not found; compact_chart test will not run")
endif()
