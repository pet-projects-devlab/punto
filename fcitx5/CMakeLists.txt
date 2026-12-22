find_package(Fcitx5Core 5.1.7 REQUIRED)
find_package(Fcitx5Utils 5.1.7 REQUIRED)
find_package(Fcitx5Config 5.1.7 REQUIRED)
find_package(Fcitx5ModuleClipboard REQUIRED)

add_library(punto MODULE punto_addon.cpp)
target_link_libraries(punto PRIVATE punto::core punto_warnings Fcitx5::Core Fcitx5::Config Fcitx5::Utils
    Fcitx5::Module::Clipboard)
set_target_properties(punto PROPERTIES PREFIX "lib" CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

configure_file(punto.conf.in ${CMAKE_CURRENT_BINARY_DIR}/punto.conf @ONLY)

install(TARGETS punto DESTINATION ${FCITX_INSTALL_ADDONDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/punto.conf DESTINATION ${FCITX_INSTALL_PKGDATADIR}/addon)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
