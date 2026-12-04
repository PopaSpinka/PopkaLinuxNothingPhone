# Прослойка между Qt (eglfs_kms) и ядром: передача кадра экрану — в потоке оболочки, а не в общей очереди ядра
# (kmsflip.c, docs/SMOOTH.md, раздел 7). Подключается к оболочке через LD_PRELOAD в device/naomi-shell.service.
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBDRM REQUIRED libdrm)
add_library(naomi-kmsflip SHARED kmsflip.c)
target_include_directories(naomi-kmsflip PRIVATE ${LIBDRM_INCLUDE_DIRS})
target_link_libraries(naomi-kmsflip PRIVATE ${CMAKE_DL_LIBS} m)
