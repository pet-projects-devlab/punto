add_library(punto_core STATIC
    src/controller.cpp
    src/last_word.cpp
    src/layout.cpp
    src/number_words.cpp
    src/programs.cpp
    src/selection.cpp
    src/session.cpp
    src/text_transform.cpp
    src/utf8.cpp
)
add_library(punto::core ALIAS punto_core)

target_include_directories(punto_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(punto_core PUBLIC cxx_std_20)
target_link_libraries(punto_core PRIVATE punto_warnings)
set_target_properties(punto_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
