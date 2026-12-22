find_package(Fcitx5Core 5.1.7 REQUIRED)
find_package(Fcitx5Utils 5.1.7 REQUIRED)
find_package(Fcitx5Config 5.1.7 REQUIRED)
find_package(Fcitx5ModuleClipboard REQUIRED)
find_package(Gettext REQUIRED)

add_library(punto MODULE punto_addon.cpp)
target_link_libraries(punto PRIVATE punto::core punto_warnings Fcitx5::Core Fcitx5::Config Fcitx5::Utils
    Fcitx5::Module::Clipboard)
set_target_properties(punto PROPERTIES PREFIX "lib" CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

target_compile_definitions(punto PRIVATE FCITX_GETTEXT_DOMAIN="fcitx5-punto"
    FCITX_INSTALL_LOCALEDIR="${FCITX_INSTALL_LOCALEDIR}")

# The addon file with the translated description.
configure_file(punto.conf.in ${CMAKE_CURRENT_BINARY_DIR}/punto.conf.in @ONLY)
fcitx5_translate_desktop_file(${CMAKE_CURRENT_BINARY_DIR}/punto.conf.in punto.conf)

# Below this directory, so that installing `fcitx5` alone (Arch) installs the translations too.
add_subdirectory(${PROJECT_SOURCE_DIR}/po po)

install(TARGETS punto DESTINATION ${FCITX_INSTALL_ADDONDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/punto.conf DESTINATION ${FCITX_INSTALL_PKGDATADIR}/addon)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
