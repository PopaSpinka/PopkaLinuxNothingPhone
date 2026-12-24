# НаомиФон — оболочка. Собирается на телефоне в среде сборки (docs/DEVELOPMENT.md):
#   tools/naomi build
cmake_minimum_required(VERSION 3.22)
project(naomiphone LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
# закрытые заголовки Qt берём сознательно (драйвер экрана); Qt в среде и в системе — одна сборка 6.10.2
set(QT_NO_PRIVATE_MODULE_WARNING ON)
add_compile_options(-Wno-psabi)

# NAOMI_MAINLINE (по умолчанию включено) — сборка под mainline Linux (Nothing Phone 1, Nura): только оболочка
# телефона, экран через штатный eglfs_kms. Без неё — полная сборка под Pixel 5 / Ubuntu Touch (libhybris), как в
# исходном проекте LinuxPhone; здесь она не проверяется. Что перенесено — docs/PORT.md.
option(NAOMI_MAINLINE "Сборка под mainline Linux без Android-частей" ON)

find_package(PkgConfig REQUIRED)
if(NAOMI_MAINLINE)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui GuiPrivate Qml Quick QuickPrivate DBus Network WaylandCompositor
                                              WaylandCompositorPrivate ShaderTools)
    # «Браузер» (apps/web, docs/WEB.md) — если в системе есть Qt WebEngine с заголовками (qt6-qtwebengine-dev)
    find_package(Qt6 6.5 QUIET COMPONENTS WebEngineQuick WebEngineCore Sql)
    add_subdirectory(input)
    pkg_check_modules(GLES REQUIRED IMPORTED_TARGET egl glesv2 gbm)
    add_subdirectory(stream)
    add_subdirectory(files)
    add_subdirectory(preview)
    add_subdirectory(term)
    add_subdirectory(app)
    add_subdirectory(kmsflip)
    add_subdirectory(naomid)
    add_subdirectory(watchd)
    if(TARGET Qt6::WebEngineQuick AND TARGET Qt6::Sql)
        add_subdirectory(apps/web)
    else()
        message(STATUS "Qt WebEngine нет — «Браузер» не собирается (docs/WEB.md)")
    endif()
else()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui GuiPrivate Qml Quick QuickPrivate DBus Network Sql WaylandCompositor
                                              WaylandCompositorPrivate
                                              EglFSDeviceIntegrationPrivate ShaderTools)
    pkg_check_modules(HYBRIS REQUIRED IMPORTED_TARGET libhwc2 hwcomposer-egl libhardware)
    pkg_check_modules(GLES REQUIRED IMPORTED_TARGET egl glesv2)

    add_subdirectory(display)
    add_subdirectory(input)
    add_subdirectory(stream)
    add_subdirectory(files)
    add_subdirectory(preview)
    add_subdirectory(app)
    add_subdirectory(apps/web)
    add_subdirectory(apps/game)
    add_subdirectory(term)
    add_subdirectory(naomid)
endif()

# общий QML-модуль Naomi.Ui (тема, переключатели) — для оболочки и программ: <сборка>/qml/Naomi/Ui.
# Копируется при каждой сборке, удалённые файлы тоже уходят. Шейдеры (shaders/*.frag, GLSL 440) qsb переводит
# для OpenGL ES видеочипа телефона — рядом, в *.frag.qsb (их и берёт ShaderEffect); версии — те же, что у
# встроенного вершинного шейдера ShaderEffect (100 es, 120, 150): иначе «shader version mismatch»
add_custom_target(naomi-ui-qml ALL
    COMMAND ${CMAKE_COMMAND} -E rm -rf ${CMAKE_BINARY_DIR}/qml
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/ui ${CMAKE_BINARY_DIR}/qml
    COMMAND $<TARGET_FILE:Qt6::qsb> --glsl "100 es,120,150" -o ${CMAKE_BINARY_DIR}/qml/Naomi/Ui/shaders/morph.frag.qsb
            ${CMAKE_SOURCE_DIR}/ui/Naomi/Ui/shaders/morph.frag
    COMMAND $<TARGET_FILE:Qt6::qsb> --glsl "100 es,120,150" -o ${CMAKE_BINARY_DIR}/qml/Naomi/Ui/shaders/edgeblur.frag.qsb
            ${CMAKE_SOURCE_DIR}/ui/Naomi/Ui/shaders/edgeblur.frag
    COMMAND $<TARGET_FILE:Qt6::qsb> --glsl "100 es,120,150" -o ${CMAKE_BINARY_DIR}/qml/Naomi/Ui/shaders/reveal.frag.qsb
            ${CMAKE_SOURCE_DIR}/ui/Naomi/Ui/shaders/reveal.frag)
