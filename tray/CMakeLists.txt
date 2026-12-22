find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets DBus)

# The target name `punto` belongs to the Fcitx5 addon.
add_executable(punto_tray src/main.cpp)
target_link_libraries(punto_tray PRIVATE punto_warnings Qt6::Widgets Qt6::DBus)
set_target_properties(punto_tray PROPERTIES OUTPUT_NAME punto AUTOMOC ON)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
