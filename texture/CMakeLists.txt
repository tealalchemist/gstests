cmake_minimum_required(VERSION 3.20)

project(texture)

add_executable(texture
  main.cpp
  texture.h
  texture.cpp
  types.h
)

target_link_libraries(texture PRIVATE
  kernel dma graph packet draw $<$<BOOL:1>:debug>
)

 set_target_properties(texture PROPERTIES SUFFIX ".elf")