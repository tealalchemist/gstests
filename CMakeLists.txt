cmake_minimum_required(VERSION 3.20)

project(tests)

include(./build/config.cmake)

add_subdirectory(common)
add_subdirectory(texture)
add_subdirectory(depth)