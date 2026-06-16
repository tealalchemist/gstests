cmake_minimum_required(VERSION 3.20)

project(depth)

add_executable(depth
  depth.cpp
)

target_link_libraries(depth PRIVATE
  config common
)

 set_target_properties(depth PROPERTIES SUFFIX ".elf")