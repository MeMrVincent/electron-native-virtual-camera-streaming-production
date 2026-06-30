cmake_minimum_required(VERSION 3.20)
project(VincentFrameWriter LANGUAGES CXX)

add_executable(VincentFrameWriter
  src/VincentFrameWriter.cpp
)

target_compile_features(VincentFrameWriter PRIVATE cxx_std_17)
target_compile_definitions(VincentFrameWriter PRIVATE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
  UNICODE
  _UNICODE
)

# Reference FrameProtocol.h from virtual-camera (Shared memory protocol definition)
target_include_directories(VincentFrameWriter PRIVATE
  ../virtual-camera/src
)
