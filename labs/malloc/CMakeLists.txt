cmake_minimum_required(VERSION 3.16)
project(malloc_variant12 C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_executable(malloc main.c)
configure_file(commands.txt commands.txt COPYONLY)

enable_testing()
add_executable(lab_tests tests/test.c)
add_test(NAME allocator_and_products COMMAND lab_tests)
add_test(NAME example COMMAND malloc 1024 first commands.txt)
set_tests_properties(example PROPERTIES PASS_REGULAR_EXPRESSION
    "7 0.5 20 15[\r\n]+2 0.75 80 10[\r\n]+1 1 50 0[\r\n]+4 2.5 100 10[\r\n]+\\[0x0\\|10\\]")
