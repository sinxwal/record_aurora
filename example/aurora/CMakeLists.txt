# CMAKE_SYSTEM_PROCESSOR - CPU architecture name (armv7l, aarch64, x86_64)
# CMAKE_BUILD_TYPE       - Build mode (debug, profile, release)
# PSDK_VERSION           - Build psdk exact version
# PSDK_MAJOR             - Build psdk major version

cmake_minimum_required(VERSION 3.10)
project(${FLUTTER_PROJECT_NAME} LANGUAGES CXX)

include(GNUInstallDirs)

find_package(PkgConfig REQUIRED)
pkg_check_modules(VO_AACENC REQUIRED IMPORTED_TARGET vo-aacenc)

set(BINARY_NAME ${CMAKE_PROJECT_NAME})
set(FLUTTER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/flutter)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_FLAGS "-Wall -Wextra")
set(CMAKE_CXX_FLAGS_RELEASE "-O3")

set(CMAKE_SKIP_RPATH OFF)
set(CMAKE_INSTALL_RPATH "\$ORIGIN/../share/${BINARY_NAME}/lib")

add_executable(${BINARY_NAME} main.cpp)

include(flutter/generated_plugins.cmake)

set(PACKAGE_INSTALL_DIR    ${CMAKE_INSTALL_DATADIR}/${BINARY_NAME})
set(DESKTOP_INSTALL_DIR    ${CMAKE_INSTALL_DATADIR}/applications)
set(ICONS_INSTALL_ROOT_DIR ${CMAKE_INSTALL_DATADIR}/icons/hicolor)

install(FILES     ${PROJECT_BINARY_DIR}/bundle/icudtl.dat     DESTINATION ${PACKAGE_INSTALL_DIR})
install(DIRECTORY ${PROJECT_BINARY_DIR}/bundle/flutter_assets DESTINATION ${PACKAGE_INSTALL_DIR})
install(DIRECTORY ${PROJECT_BINARY_DIR}/bundle/lib            DESTINATION ${PACKAGE_INSTALL_DIR})

set(VO_AACENC_RUNTIME_LIBRARY "${pkgcfg_lib_VO_AACENC_vo-aacenc}")
if(VO_AACENC_RUNTIME_LIBRARY AND EXISTS "${VO_AACENC_RUNTIME_LIBRARY}")
    get_filename_component(VO_AACENC_RUNTIME_LIBRARY_REAL "${VO_AACENC_RUNTIME_LIBRARY}" REALPATH)
    get_filename_component(VO_AACENC_RUNTIME_LIBRARY_REAL_NAME "${VO_AACENC_RUNTIME_LIBRARY_REAL}" NAME)

    add_custom_command(
        TARGET ${BINARY_NAME}
        POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${VO_AACENC_RUNTIME_LIBRARY_REAL}"
                "${PROJECT_BINARY_DIR}/bundle/lib/${VO_AACENC_RUNTIME_LIBRARY_REAL_NAME}"
        COMMAND "${CMAKE_COMMAND}" -E create_symlink
                "${VO_AACENC_RUNTIME_LIBRARY_REAL_NAME}"
                "${PROJECT_BINARY_DIR}/bundle/lib/libvo-aacenc.so.0"
        VERBATIM
    )
endif()

install(TARGETS ${BINARY_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES desktop/${BINARY_NAME}.desktop DESTINATION ${DESKTOP_INSTALL_DIR})

foreach(ICONS_SIZE 86x86 108x108 128x128 172x172)
    install(FILES icons/${ICONS_SIZE}.png
            RENAME ${BINARY_NAME}.png
            DESTINATION ${ICONS_INSTALL_ROOT_DIR}/${ICONS_SIZE}/apps/)
endforeach(ICONS_SIZE)
