find_program(GJS gjs REQUIRED)

add_test(NAME "gnome extension files"
    COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/installed_files.sh ${PROJECT_BINARY_DIR})
