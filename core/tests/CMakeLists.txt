find_package(Catch2 3 REQUIRED)
include(Catch)

add_executable(punto_core_tests
    layout_conversion_test.cpp
    guess_source_test.cpp
    last_word_test.cpp
)
target_link_libraries(punto_core_tests PRIVATE punto::core Catch2::Catch2WithMain)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(punto_core_tests PRIVATE -Wall -Wextra -Wpedantic)
    if(PUNTO_WERROR)
        target_compile_options(punto_core_tests PRIVATE -Werror)
    endif()
endif()

catch_discover_tests(punto_core_tests)
