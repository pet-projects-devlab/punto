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
fcitx5_translate_desktop_file(${PROJECT_BINARY_DIR}/fcitx5/punto.conf.in ${PUNTO_TEST_DATA_DIR}/addon/punto.conf)
foreach(addon clipboard puntotestim testfrontend testui)
    configure_file(${addon}.conf.in ${PUNTO_TEST_DATA_DIR}/addon/${addon}.conf COPYONLY)
endforeach()

# The translations where gettext finds them: <build>/fcitx5/tests/translations/<language>/LC_MESSAGES.
set(PUNTO_TEST_TRANSLATION_DIR ${CMAKE_CURRENT_BINARY_DIR}/translations)
set(PUNTO_TEST_MO ${PUNTO_TEST_TRANSLATION_DIR}/ru/LC_MESSAGES/fcitx5-punto.mo)
add_custom_command(OUTPUT ${PUNTO_TEST_MO}
    COMMAND ${CMAKE_COMMAND} -E copy ${PROJECT_BINARY_DIR}/fcitx5/po/fcitx5-punto-ru.mo ${PUNTO_TEST_MO}
    DEPENDS fcitx5-punto-translation ${PROJECT_BINARY_DIR}/fcitx5/po/fcitx5-punto-ru.mo)
add_custom_target(punto_test_translation ALL DEPENDS ${PUNTO_TEST_MO})

add_executable(punto_fcitx5_tests punto_addon_test.cpp)
target_link_libraries(punto_fcitx5_tests PRIVATE
    punto_warnings Fcitx5::Core Fcitx5::Utils Fcitx5::Module::Clipboard Fcitx5::Module::TestFrontend
    Catch2::Catch2WithMain)
target_compile_definitions(punto_fcitx5_tests PRIVATE
    PUNTO_ADDON_DIR="$<TARGET_FILE_DIR:punto>"
    PUNTO_TESTIM_DIR="$<TARGET_FILE_DIR:puntotestim>"
    PUNTO_TEST_DATA_DIR="${PUNTO_TEST_DATA_DIR}"
    PUNTO_TEST_TRANSLATION_DIR="${PUNTO_TEST_TRANSLATION_DIR}")
# A Russian locale for the decimal separator and translation tests; without `localedef` or the locale
# sources they are left out.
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
    message(STATUS "Punto: no Russian test locale, the decimal separator and translation tests are not built")
endif()

add_dependencies(punto_fcitx5_tests punto puntotestim puntotestclipboard punto_test_translation)

catch_discover_tests(punto_fcitx5_tests)
