cmake_minimum_required(VERSION 3.20)

project(common)

add_library(common STATIC
  gs.cpp
  gs.h
  types.h
)

target_link_libraries(common PRIVATE
  config kernel dma graph packet draw $<$<BOOL:1>:debug>
)