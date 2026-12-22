find_package(Catch2 3 REQUIRED)
find_package(Fcitx5ModuleTestFrontend REQUIRED)
include(Catch)

# Test input method standing in for `keyboard-us` and `keyboard-ru`.
add_library(puntotestim MODULE puntotestim.cpp)
target_link_libraries(puntotestim PRIVATE punto_warnings Fcitx5::Core)
set_target_properties(puntotestim PROPERTIES PREFIX "lib")

# Module standing in for the Fcitx5 clipboard module.
add_library(puntotestclipboard MODULE puntotestclipboard.cpp)
target_link_libraries(puntotestclipboard PRIVATE punto_warnings Fcitx5::Core Fcitx5::Module::Clipboard)
set_target_properties(puntotestclipboard PROPERTIES PREFIX "lib")

# Addon files in the test data directory: <build>/fcitx5/tests/data/addon/*.conf
set(PUNTO_TEST_DATA_DIR ${CMAKE_CURRENT_BINARY_DIR}/data)
configure_file(${PROJECT_SOURCE_DIR}/fcitx5/punto.conf.in ${PUNTO_TEST_DATA_DIR}/addon/punto.conf @ONLY)
foreach(addon clipboard puntotestim testfrontend testui)
    configure_file(${addon}.conf.in ${PUNTO_TEST_DATA_DIR}/addon/${addon}.conf COPYONLY)
endforeach()

add_executable(punto_fcitx5_tests punto_addon_test.cpp)
target_link_libraries(punto_fcitx5_tests PRIVATE
    punto_warnings Fcitx5::Core Fcitx5::Utils Fcitx5::Module::Clipboard Fcitx5::Module::TestFrontend
    Catch2::Catch2WithMain)
target_compile_definitions(punto_fcitx5_tests PRIVATE
    PUNTO_ADDON_DIR="$<TARGET_FILE_DIR:punto>"
    PUNTO_TESTIM_DIR="$<TARGET_FILE_DIR:puntotestim>"
    PUNTO_TEST_DATA_DIR="${PUNTO_TEST_DATA_DIR}")
# A Russian locale for the decimal separator test; without `localedef` or the locale sources the test is
# left out.
set(PUNTO_TEST_LOCALE_DIR ${CMAKE_CURRENT_BINARY_DIR}/locale)
find_program(LOCALEDEF localedef)
if(LOCALEDEF AND NOT EXISTS ${PUNTO_TEST_LOCALE_DIR}/ru_RU.UTF-8/LC_NUMERIC)
    file(MAKE_DIRECTORY ${PUNTO_TEST_LOCALE_DIR})
    execute_process(COMMAND ${LOCALEDEF} -i ru_RU -f UTF-8 ${PUNTO_TEST_LOCALE_DIR}/ru_RU.UTF-8
        OUTPUT_QUIET ERROR_QUIET)
endif()
if(EXISTS ${PUNTO_TEST_LOCALE_DIR}/ru_RU.UTF-8/LC_NUMERIC)
    target_compile_definitions(punto_fcitx5_tests PRIVATE PUNTO_TEST_LOCALE_DIR="${PUNTO_TEST_LOCALE_DIR}")
else()
    message(STATUS "Punto: no Russian test locale, the decimal separator test is not built")
endif()

add_dependencies(punto_fcitx5_tests punto puntotestim puntotestclipboard)

catch_discover_tests(punto_fcitx5_tests)
