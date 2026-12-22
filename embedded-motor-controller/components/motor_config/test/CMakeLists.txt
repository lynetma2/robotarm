cmake_minimum_required(VERSION 3.16)
project(motor_config_tests C)
set(CMAKE_C_STANDARD 11)

add_executable(motor_config_tests
        test_motor_config.c
        ../motor_config_validate.c
        ../motor_config_defaults.c
        ../motor_config_derive.c
)
target_include_directories(motor_config_tests PRIVATE ../include)

enable_testing()
add_test(NAME motor_config_tests COMMAND motor_config_tests)