cmake_minimum_required(VERSION 3.16)
project(motion_trajectory_tests C)
set(CMAKE_C_STANDARD 11)

add_executable(motion_trajectory_tests
        test_motion_trajectory.c
        ../src/motion_trajectory.c
)
target_include_directories(motion_trajectory_tests PRIVATE ../include)

enable_testing()
add_test(NAME motion_trajectory_tests COMMAND motion_trajectory_tests)