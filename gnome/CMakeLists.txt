include(GNUInstallDirs)

set(PUNTO_EXTENSION punto@devlab.by)
set(PUNTO_EXTENSION_FOLDER ${CMAKE_INSTALL_DATADIR}/gnome-shell/extensions/${PUNTO_EXTENSION})
configure_file(extension/metadata.json.in ${CMAKE_CURRENT_BINARY_DIR}/metadata.json @ONLY)
install(DIRECTORY extension/ DESTINATION ${PUNTO_EXTENSION_FOLDER}
    PATTERN "*.in" EXCLUDE)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/metadata.json
    DESTINATION ${PUNTO_EXTENSION_FOLDER})

# The setup command imports its rules from the folder of the extension.
set(PUNTO_SETUP_MODULE ${CMAKE_INSTALL_FULL_DATADIR}/gnome-shell/extensions/${PUNTO_EXTENSION}/setup.js)
configure_file(setup/punto-gnome-setup.in ${CMAKE_CURRENT_BINARY_DIR}/punto-gnome-setup @ONLY)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/punto-gnome-setup DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES setup/setup.js DESTINATION ${PUNTO_EXTENSION_FOLDER})

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
