cmake_minimum_required(VERSION 3.25)
project(Punto LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PUNTO_WERROR "Treat compiler warnings as errors" OFF)

include(CTest)

add_subdirectory(core)
