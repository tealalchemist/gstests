cmake_minimum_required(VERSION 3.20)

project(texture)

add_executable(texture
  main.cpp
  texture.h
  texture.cpp
)

target_link_libraries(texture PRIVATE
  config common
)

 set_target_properties(texture PROPERTIES SUFFIX ".elf")