find_package(Catch2 3 REQUIRED)
include(Catch)

add_executable(punto_core_tests
    controller_test.cpp
    layout_conversion_test.cpp
    guess_source_test.cpp
    last_word_test.cpp
    number_words_test.cpp
    programs_test.cpp
    selection_test.cpp
    session_test.cpp
    text_transform_test.cpp
)
target_link_libraries(punto_core_tests PRIVATE punto::core punto_warnings Catch2::Catch2WithMain)

catch_discover_tests(punto_core_tests)
