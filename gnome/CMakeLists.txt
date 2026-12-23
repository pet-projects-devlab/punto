include(GNUInstallDirs)

set(PUNTO_EXTENSION punto@devlab.by)
configure_file(extension/metadata.json.in ${CMAKE_CURRENT_BINARY_DIR}/metadata.json @ONLY)
install(DIRECTORY extension/ DESTINATION ${CMAKE_INSTALL_DATADIR}/gnome-shell/extensions/${PUNTO_EXTENSION}
    PATTERN "*.in" EXCLUDE)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/metadata.json
    DESTINATION ${CMAKE_INSTALL_DATADIR}/gnome-shell/extensions/${PUNTO_EXTENSION})

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
