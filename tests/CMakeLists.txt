# Tests for the parser and merge logic. They run on the PC, not on the Pico.
cmake_minimum_required(VERSION 3.13)
project(hid_merger_tests C)

set(CMAKE_C_STANDARD 11)
enable_testing()

add_executable(test_merge
    test_merge.c
    ../src/hid_parser.c
    ../src/merge.c
    ../src/output.c
)
target_include_directories(test_merge PRIVATE ../src)
target_compile_definitions(test_merge PRIVATE HID_MERGER_HOST_TEST)
target_compile_options(test_merge PRIVATE -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover)
target_link_options(test_merge PRIVATE -fsanitize=address,undefined)

add_test(NAME merge COMMAND test_merge)
