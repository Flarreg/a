cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(PhysicsLab VERSION 0.1.0)

add_library(${PROJECT_NAME} SHARED
    src/main.cpp
    src/core/CodeScan.cpp
    src/core/MathBits.cpp
    src/core/Runner.cpp
    src/core/Tests.cpp
    src/game/Dumps.cpp
    src/game/Exe.cpp
    src/game/Hooks.cpp
    src/game/Lab.cpp
    src/game/Recorder.cpp
    src/game/Session.cpp
    src/game/Shake.cpp
    src/game/System.cpp
    src/game/Words.cpp
    src/ui/Cover.cpp
    src/ui/Panel.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE src)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Please define GEODE_SDK environment variable to point to Geode")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(${PROJECT_NAME})
