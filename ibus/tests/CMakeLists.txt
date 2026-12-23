find_package(Catch2 3 REQUIRED)
include(Catch)

add_executable(punto_ibus_tests adapter_test.cpp hotkeys_test.cpp output_queue_test.cpp)
target_link_libraries(punto_ibus_tests PRIVATE punto_ibus_lib punto_warnings Catch2::Catch2WithMain)
catch_discover_tests(punto_ibus_tests)

# Runs the built program with a real ibus-daemon on a private session bus; needs `ibus`, but no display.
add_executable(punto_ibus_daemon_tests client.cpp engine_test.cpp link_test.cpp)
target_link_libraries(punto_ibus_daemon_tests PRIVATE punto_warnings PkgConfig::IBUS Catch2::Catch2WithMain)
add_dependencies(punto_ibus_daemon_tests punto_ibus_engine)

# The component file as it is installed, but with the path of the built program.
set(PUNTO_IBUS_TESTS ${CMAKE_CURRENT_BINARY_DIR}/punto_ibus_daemon_tests)
set(PUNTO_IBUS_PROGRAM ${PROJECT_BINARY_DIR}/ibus/ibus-engine-punto)
configure_file(${PROJECT_SOURCE_DIR}/ibus/data/punto.xml.in ${CMAKE_CURRENT_BINARY_DIR}/component/punto.xml @ONLY)
configure_file(run-ibus-tests.in ${CMAKE_CURRENT_BINARY_DIR}/run-ibus-tests @ONLY
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

target_compile_definitions(punto_ibus_daemon_tests PRIVATE PUNTO_IBUS_PROGRAM="${PUNTO_IBUS_PROGRAM}")

add_test(NAME punto_ibus_daemon_tests COMMAND ${CMAKE_CURRENT_BINARY_DIR}/run-ibus-tests)
