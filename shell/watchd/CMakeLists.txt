# naomi-watchd — связь с часами PopkaWatch (docs/WATCH.md): служба пользователя, без интерфейса.
# Запуск — device/naomi-watch.service (ставит tools/phone install, или вручную — docs/WATCH.md).
add_executable(naomi-watchd main.cpp
    watch.cpp watch.h
    proto.cpp proto.h
    ${CMAKE_SOURCE_DIR}/app/dbus_plain.cpp ${CMAKE_SOURCE_DIR}/app/dbus_plain.h
    ${CMAKE_SOURCE_DIR}/app/unix_signals.cpp ${CMAKE_SOURCE_DIR}/app/unix_signals.h)
target_include_directories(naomi-watchd PRIVATE ${CMAKE_SOURCE_DIR}/app)
target_link_libraries(naomi-watchd PRIVATE Qt6::Core Qt6::DBus Qt6::Network)
