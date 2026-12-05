cmake_minimum_required(VERSION 3.24)
project(glTFAnimationInspector VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

FetchContent_Declare(glm
    URL https://codeload.github.com/g-truc/glm/tar.gz/refs/tags/1.0.1
    URL_HASH SHA256=9f3174561fd26904b23f0db5e560971cbf9b3cbda0b280f04d5c379d03bf234c
    SOURCE_SUBDIR headers-only
)
FetchContent_Declare(cgltf
    URL https://codeload.github.com/jkuhlmann/cgltf/tar.gz/refs/tags/v1.15
    URL_HASH SHA256=84e352092e5cd6aab7f66de62ddb66beb5e6f18d412ca9d12950d7a55bfef25a
)
FetchContent_MakeAvailable(glm cgltf)

add_library(inspector-core src/glb.cpp src/pose.cpp src/compare.cpp)
target_compile_features(inspector-core PUBLIC cxx_std_17)
target_include_directories(inspector-core PUBLIC src)
target_include_directories(inspector-core SYSTEM PRIVATE "${cgltf_SOURCE_DIR}")
target_include_directories(inspector-core SYSTEM PUBLIC "${glm_SOURCE_DIR}")

add_executable(gltf-inspector src/main.cpp)
target_link_libraries(gltf-inspector PRIVATE inspector-core)

include(CTest)
if(BUILD_TESTING)
    add_executable(pose-test tests/pose_test.cpp)
    target_link_libraries(pose-test PRIVATE inspector-core)
    add_test(NAME pose-evaluation COMMAND pose-test "${CMAKE_CURRENT_SOURCE_DIR}/assets/fixtures")
    add_executable(compare-test tests/compare_test.cpp)
    target_link_libraries(compare-test PRIVATE inspector-core)
    add_test(NAME export-comparison COMMAND compare-test "${CMAKE_CURRENT_SOURCE_DIR}/assets/fixtures")
endif()
