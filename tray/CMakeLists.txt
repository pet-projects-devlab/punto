find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets DBus)

add_library(punto_tray_lib STATIC
    src/addon_link.cpp
    src/icon.cpp
    src/texts.cpp
    src/tray_area.cpp
    src/tray_ui.cpp
)
target_include_directories(punto_tray_lib PUBLIC src)
target_link_libraries(punto_tray_lib PUBLIC Qt6::Widgets Qt6::DBus PRIVATE punto_warnings)
set_target_properties(punto_tray_lib PROPERTIES AUTOMOC ON)

# The target name `punto` belongs to the Fcitx5 addon.
add_executable(punto_tray src/main.cpp)
target_link_libraries(punto_tray PRIVATE punto_tray_lib punto_warnings)
set_target_properties(punto_tray PROPERTIES OUTPUT_NAME punto AUTOMOC ON)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
