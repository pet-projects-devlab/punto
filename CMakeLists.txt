cmake_minimum_required(VERSION 3.25)
project(Punto LANGUAGES CXX)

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
