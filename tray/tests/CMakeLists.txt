find_package(Catch2 3 REQUIRED)

add_executable(punto_tray_tests
    main.cpp
    fakes.hpp
    fakes_test.cpp
    addon_link_test.cpp
    program_title_test.cpp
    tray_ui_test.cpp
    tray_area_test.cpp
    program_test.cpp
)
target_link_libraries(punto_tray_tests PRIVATE punto_tray_lib punto_warnings Catch2::Catch2)
set_target_properties(punto_tray_tests PROPERTIES AUTOMOC ON)

# The tests run on a private session bus that could start Fcitx5: the service file of the fake only
# creates the marker file.
set(PUNTO_TRAY_TESTS ${CMAKE_CURRENT_BINARY_DIR}/punto_tray_tests)
set(PUNTO_TEST_DATA_HOME ${CMAKE_CURRENT_BINARY_DIR}/data)
set(PUNTO_FCITX_STARTED ${CMAKE_CURRENT_BINARY_DIR}/fcitx5-started)
configure_file(org.fcitx.Fcitx5.service.in
    ${PUNTO_TEST_DATA_HOME}/dbus-1/services/org.fcitx.Fcitx5.service @ONLY)
configure_file(run-tray-tests.in ${CMAKE_CURRENT_BINARY_DIR}/run-tray-tests @ONLY
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
target_compile_definitions(punto_tray_tests PRIVATE
    PUNTO_FCITX_STARTED="${PUNTO_FCITX_STARTED}"
    PUNTO_PROGRAM="$<TARGET_FILE:punto_tray>")
add_dependencies(punto_tray_tests punto_tray)

add_test(NAME punto_tray_tests COMMAND ${CMAKE_CURRENT_BINARY_DIR}/run-tray-tests)
