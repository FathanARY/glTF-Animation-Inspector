cmake_minimum_required(VERSION 3.24)
project(glTFAnimationInspector VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(gltf-inspector src/main.cpp)
target_compile_features(gltf-inspector PRIVATE cxx_std_17)
