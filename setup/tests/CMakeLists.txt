find_program(BASH_PROGRAM bash REQUIRED)

add_test(NAME "Setup scripts match their sources"
    COMMAND ${BASH_PROGRAM} ${CMAKE_CURRENT_SOURCE_DIR}/generate_test.sh)
