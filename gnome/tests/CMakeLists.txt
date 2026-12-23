find_program(GJS gjs REQUIRED)

add_test(NAME "gnome extension files"
    COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/installed_files.sh ${PROJECT_BINARY_DIR})

# The setup command with the module of the source folder.
set(PUNTO_SETUP_MODULE ${PROJECT_SOURCE_DIR}/gnome/setup/setup.js)
set(PUNTO_GNOME_SETUP ${CMAKE_CURRENT_BINARY_DIR}/punto-gnome-setup)
configure_file(../setup/punto-gnome-setup.in ${PUNTO_GNOME_SETUP} @ONLY
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

set(runners run-gnome-tests)
if(PUNTO_IBUS)
    list(APPEND runners run-gnome-engine-tests)
endif()
foreach(runner IN LISTS runners)
    configure_file(${runner}.in ${CMAKE_CURRENT_BINARY_DIR}/${runner} @ONLY
        FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    add_test(NAME ${runner} COMMAND ${CMAKE_CURRENT_BINARY_DIR}/${runner})
    set_tests_properties(${runner} PROPERTIES TIMEOUT 120)
endforeach()
