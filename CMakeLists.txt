cmake_minimum_required(VERSION 3.25)
project(Punto VERSION 0.4.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PUNTO_WERROR "Treat compiler warnings as errors" OFF)

include(CTest)

# Warning flags shared by every target of the project.
add_library(punto_warnings INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(punto_warnings INTERFACE -Wall -Wextra -Wpedantic)
    if(PUNTO_WERROR)
        target_compile_options(punto_warnings INTERFACE -Werror)
    endif()
endif()

add_subdirectory(core)

option(PUNTO_FCITX5 "Build the Fcitx5 addon" ON)
if(PUNTO_FCITX5)
    add_subdirectory(fcitx5)
endif()

option(PUNTO_TRAY "Build the Qt6 tray program" OFF)
if(PUNTO_TRAY)
    add_subdirectory(tray)
endif()

option(PUNTO_IBUS "Build the IBus engine program" OFF)
if(PUNTO_IBUS)
    add_subdirectory(ibus)
endif()

option(PUNTO_GNOME "Install the GNOME Shell extension" OFF)
if(PUNTO_GNOME)
    add_subdirectory(gnome)
endif()

if(BUILD_TESTING)
    add_subdirectory(setup/tests)
endif()
