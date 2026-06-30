cmake_minimum_required(VERSION 3.20)
project(VincentVirtualCamera LANGUAGES CXX)

add_library(VincentVirtualCamera SHARED
  src/VincentVirtualCamera.cpp
  src/VincentVirtualCamera.def
)

set_target_properties(VincentVirtualCamera PROPERTIES
  OUTPUT_NAME VincentVirtualCameraRuntime
)

target_compile_features(VincentVirtualCamera PRIVATE cxx_std_17)
target_compile_definitions(VincentVirtualCamera PRIVATE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
  UNICODE
  _UNICODE
)

target_link_libraries(VincentVirtualCamera PRIVATE
  ole32
  oleaut32
  strmiids
  uuid
  winmm
)
