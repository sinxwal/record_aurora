# SPDX-FileCopyrightText: Copyright 2024 Open Mobile Platform LLC <community@omp.ru>
# SPDX-License-Identifier: BSD-3-Clause
cmake_minimum_required(VERSION 3.10)

set(PROJECT_NAME record_aurora)
set(PLUGIN_NAME record_aurora_platform_plugin)

project(${PROJECT_NAME} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_FLAGS "-Wall -Wextra -Wno-psabi")
set(CMAKE_CXX_FLAGS_RELEASE "-O3")

find_package(PkgConfig REQUIRED)
pkg_check_modules(PULSE_SIMPLE REQUIRED IMPORTED_TARGET libpulse-simple)
pkg_check_modules(OGG REQUIRED IMPORTED_TARGET ogg)
pkg_check_modules(OPUS REQUIRED IMPORTED_TARGET opus)
pkg_check_modules(VO_AACENC REQUIRED IMPORTED_TARGET vo-aacenc)

add_library(${PLUGIN_NAME} SHARED 
    audiorecorder.cpp
    audiorecorder.h
    record_aurora_plugin_impl.cpp
    record_aurora_plugin_impl.h
    record_aurora_plugin.cpp
)

set_target_properties(${PLUGIN_NAME} PROPERTIES CXX_VISIBILITY_PRESET hidden)
target_link_libraries(${PLUGIN_NAME} PRIVATE aurora_embedder::aurora_embedder)
target_link_libraries(${PLUGIN_NAME} PUBLIC
    PkgConfig::PULSE_SIMPLE
    PkgConfig::OGG
    PkgConfig::OPUS
    PkgConfig::VO_AACENC
)

# Add client_wrapper source.
include(AuroraClientWrapper)
ADD_CLIENT_WRAPPER_SOURCE(${PLUGIN_NAME})
target_include_directories(${PLUGIN_NAME} PUBLIC ${AURORA_CLIENT_WRAPPER_MODULE_DIR}/include)

target_include_directories(${PLUGIN_NAME} PUBLIC 
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/include/${PROJECT_NAME}
)

target_compile_definitions(${PLUGIN_NAME} PRIVATE PLUGIN_IMPL)
