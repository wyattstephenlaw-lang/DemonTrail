cmake_minimum_required(VERSION 3.25)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

if ("${CMAKE_SYSTEM_NAME}" STREQUAL "iOS" OR IOS)
    set(CMAKE_OSX_ARCHITECTURES "arm64")
else()
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
endif()

project(LevelTrails VERSION 1.1.0)

add_library(${PROJECT_NAME} SHARED
    src/Ui.cpp
    src/Sheet.cpp
    src/DemonList.cpp
    src/TierUp.cpp
    src/RankUp.cpp
    src/Medal.cpp
    src/Similar.cpp
    src/GdFetch.cpp
    src/Saved.cpp
    src/Scan.cpp
    src/Builder.cpp
    src/Flows.cpp
    src/Deco.cpp
    src/Screens.cpp
    src/Scenery.cpp
    src/ThemeArt.cpp
    src/Map.cpp
    src/Popups.cpp
    src/Picker.cpp
    src/Hooks.cpp
)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Please define GEODE_SDK environment variable to point to Geode")
else()
    message(STATUS "Found Geode: $ENV{GEODE_SDK}")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

setup_geode_mod(${PROJECT_NAME})
