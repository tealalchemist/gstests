cmake_minimum_required(VERSION 3.20)

set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(config INTERFACE)

target_include_directories(config INTERFACE
  ${PROJECT_SOURCE_DIR}
)

target_compile_features(config INTERFACE
  cxx_std_20
)

target_link_libraries(config INTERFACE
  kernel dma graph packet draw
)