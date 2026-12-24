# naomi-web — «Браузер»: Naomi Web с НаомиОС (docs/WEB.md), отдельный процесс, клиент Wayland оболочки
# (запускает её оболочка: app_launcher). Движок — Qt WebEngine системы (Chromium 134); полосу рисует стол.
add_executable(naomi-web main.cpp web_bridge.cpp web_bridge.h web_store.cpp web_store.h web_filter.cpp web_filter.h
    ${CMAKE_SOURCE_DIR}/app/unix_signals.cpp ${CMAKE_SOURCE_DIR}/app/unix_signals.h)
# своё только для телефона владельца (папка private/, в выпуск не идёт); без неё — как есть
include(${CMAKE_CURRENT_SOURCE_DIR}/private/private.cmake OPTIONAL)
# заголовков Qt WebEngine в среде сборки нет — связываем с библиотеками системы напрямую (main.cpp); три заголовка
# API перехватчика запросов — в third_party (README.md там)
# На телефоне (Nura) заголовки есть (qt6-qtwebengine-dev) — берём их, third_party не нужен
if(TARGET Qt6::WebEngineQuick)
    target_include_directories(naomi-web PRIVATE ${CMAKE_SOURCE_DIR}/app)
    target_link_libraries(naomi-web PRIVATE naomi-input Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::Sql Qt6::DBus
        Qt6::WebEngineQuick Qt6::WebEngineCore)
else()
    target_include_directories(naomi-web PRIVATE ${CMAKE_SOURCE_DIR}/app ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
    find_library(QT_WEBENGINE_QUICK NAMES libQt6WebEngineQuick.so.6 REQUIRED)
    find_library(QT_WEBENGINE_CORE NAMES libQt6WebEngineCore.so.6 REQUIRED)
    target_link_libraries(naomi-web PRIVATE naomi-input Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::Sql
        ${QT_WEBENGINE_QUICK} ${QT_WEBENGINE_CORE})
endif()

add_custom_target(naomi-web-qml ALL
    COMMAND ${CMAKE_COMMAND} -E rm -rf $<TARGET_FILE_DIR:naomi-web>/qml
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/qml
            $<TARGET_FILE_DIR:naomi-web>/qml
    COMMAND ${CMAKE_COMMAND} -E rm -rf $<TARGET_FILE_DIR:naomi-web>/scripts
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/scripts
            $<TARGET_FILE_DIR:naomi-web>/scripts
    COMMAND ${CMAKE_COMMAND} -E rm -rf $<TARGET_FILE_DIR:naomi-web>/newtab
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/newtab
            $<TARGET_FILE_DIR:naomi-web>/newtab
    DEPENDS naomi-web)

if(NAOMI_PRIVATE_QML)
    add_custom_command(TARGET naomi-web-qml POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy ${NAOMI_PRIVATE_QML} $<TARGET_FILE_DIR:naomi-web>/qml)
endif()

if(NAOMI_MAINLINE)
    target_compile_definitions(naomi-web PRIVATE NAOMI_DESK_IRIS)
endif()
