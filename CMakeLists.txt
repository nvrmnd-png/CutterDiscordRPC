cmake_minimum_required(VERSION 3.16)

project(CutterDiscordRPC
    VERSION 1.0.0
    DESCRIPTION "Discord Rich Presence plugin for the Cutter reverse engineering GUI"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Network Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Network Widgets)

set(CUTTER_SOURCE_DIR "" CACHE PATH "Path to a Cutter source checkout, used when no CutterConfig.cmake is installed")
set(CUTTER_IMPORT_LIB "" CACHE FILEPATH "Windows only: path to Cutter.lib, required together with CUTTER_SOURCE_DIR")

set(CUTTER_LINK_LIBS "")
set(CUTTER_EXTRA_INCLUDES "")

if(CUTTER_SOURCE_DIR)
    if(NOT EXISTS "${CUTTER_SOURCE_DIR}/src/plugins/CutterPlugin.h")
        message(FATAL_ERROR
            "CUTTER_SOURCE_DIR='${CUTTER_SOURCE_DIR}' does not look like a Cutter checkout "
            "(src/plugins/CutterPlugin.h is missing).")
    endif()

    list(APPEND CUTTER_EXTRA_INCLUDES
        "${CUTTER_SOURCE_DIR}/src"
        "${CUTTER_SOURCE_DIR}/src/core"
        "${CUTTER_SOURCE_DIR}/src/common"
        "${CUTTER_SOURCE_DIR}/src/widgets")

    find_package(PkgConfig REQUIRED)
    pkg_check_modules(RZ_CORE REQUIRED IMPORTED_TARGET rz_core)
    list(APPEND CUTTER_LINK_LIBS PkgConfig::RZ_CORE)

    if(WIN32)
        if(NOT CUTTER_IMPORT_LIB)
            message(FATAL_ERROR
                "On Windows, CUTTER_SOURCE_DIR mode also needs -DCUTTER_IMPORT_LIB=/path/to/Cutter.lib.")
        endif()
        list(APPEND CUTTER_LINK_LIBS "${CUTTER_IMPORT_LIB}")
    endif()
else()
    find_package(Cutter REQUIRED)
    list(APPEND CUTTER_LINK_LIBS Cutter::Cutter)
endif()

set(SOURCES
    src/Plugin.cpp
    src/Plugin.h
    src/CutterState.cpp
    src/CutterState.h
    src/DiscordRPC.cpp
    src/DiscordRPC.h
    src/OptionsDialog.cpp
    src/OptionsDialog.h
    src/Config.cpp
    src/Config.h)

add_library(CutterDiscordRPC MODULE ${SOURCES})

target_include_directories(CutterDiscordRPC PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CUTTER_EXTRA_INCLUDES})

target_link_libraries(CutterDiscordRPC PRIVATE
    ${CUTTER_LINK_LIBS}
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Widgets)

target_compile_definitions(CutterDiscordRPC PRIVATE
    CUTTER_DISCORD_RPC_VERSION="${PROJECT_VERSION}")

if(MSVC)
    target_compile_options(CutterDiscordRPC PRIVATE /W4 /permissive-)
else()
    target_compile_options(CutterDiscordRPC PRIVATE -Wall -Wextra -Wpedantic)
endif()

set_target_properties(CutterDiscordRPC PROPERTIES
    PREFIX ""
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)

if(NOT CUTTER_PLUGIN_DIR)
    if(WIN32)
        file(TO_CMAKE_PATH "$ENV{APPDATA}" _appdata)
        set(CUTTER_PLUGIN_DIR "${_appdata}/rizin/cutter/plugins/native"
            CACHE PATH "Directory Cutter loads native plugins from")
    elseif(APPLE)
        set(CUTTER_PLUGIN_DIR "$ENV{HOME}/Library/Application Support/rizin/cutter/plugins/native"
            CACHE PATH "Directory Cutter loads native plugins from")
    else()
        if(DEFINED ENV{XDG_DATA_HOME})
            set(_datahome "$ENV{XDG_DATA_HOME}")
        else()
            set(_datahome "$ENV{HOME}/.local/share")
        endif()
        set(CUTTER_PLUGIN_DIR "${_datahome}/rizin/cutter/plugins/native"
            CACHE PATH "Directory Cutter loads native plugins from")
    endif()
endif()

message(STATUS "CutterDiscordRPC: install destination is ${CUTTER_PLUGIN_DIR}")
install(TARGETS CutterDiscordRPC DESTINATION "${CUTTER_PLUGIN_DIR}")
