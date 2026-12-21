add_library(punto_core STATIC
    src/last_word.cpp
    src/layout.cpp
    src/utf8.cpp
)
add_library(punto::core ALIAS punto_core)

target_include_directories(punto_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(punto_core PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(punto_core PRIVATE -Wall -Wextra -Wpedantic)
    if(PUNTO_WERROR)
        target_compile_options(punto_core PRIVATE -Werror)
    endif()
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
