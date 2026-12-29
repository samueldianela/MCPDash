cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
project(MCPDash VERSION 0.3.0)

add_library(${PROJECT_NAME} SHARED
    Bridge.cpp
    GameState.cpp
    EditorObjects.cpp
    EditorConfig.cpp
    EditorGeometry.cpp
    EditorControls.cpp
    main.cpp
)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Define GEODE_SDK to point to the Geode SDK")
endif()
add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(${PROJECT_NAME})
