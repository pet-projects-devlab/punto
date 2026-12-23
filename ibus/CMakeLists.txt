include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(IBUS REQUIRED IMPORTED_TARGET ibus-1.0>=1.5.29 gio-2.0)

# Everything that needs no IBus: unit-tested with fakes.
add_library(punto_ibus_lib STATIC src/adapter.cpp src/hotkeys.cpp src/output_queue.cpp)
target_include_directories(punto_ibus_lib PUBLIC src)
target_link_libraries(punto_ibus_lib PUBLIC punto::core PRIVATE punto_warnings)

add_executable(punto_ibus_engine src/engine.cpp src/link.cpp src/main.cpp src/settings.cpp)
target_link_libraries(punto_ibus_engine PRIVATE punto_ibus_lib punto_warnings PkgConfig::IBUS)
set_target_properties(punto_ibus_engine PROPERTIES OUTPUT_NAME ibus-engine-punto)

# The component file names the installed program.
set(PUNTO_IBUS_PROGRAM ${CMAKE_INSTALL_FULL_LIBEXECDIR}/ibus-engine-punto)
configure_file(data/punto.xml.in ${CMAKE_CURRENT_BINARY_DIR}/punto.xml @ONLY)

install(TARGETS punto_ibus_engine DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/punto.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/ibus/component)
install(FILES data/org.punto.ibus.gschema.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/glib-2.0/schemas)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
