cmake_minimum_required(VERSION 3.24)
project(glTFAnimationInspector VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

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

find_package(OpenGL REQUIRED)
FetchContent_Declare(glew
    URL https://github.com/nigels-com/glew/releases/download/glew-2.2.0/glew-2.2.0.tgz
    URL_HASH SHA256=d4fc82893cfb00109578d0a1a2337fb8ca335b3ceccf97b97e5cc7f08e4353e1
    SOURCE_SUBDIR inspector-no-add-subdirectory
)
FetchContent_Declare(stb
    URL https://codeload.github.com/nothings/stb/tar.gz/6b5799bae8a1fe3792691ef4b72ae26434c3e799
    URL_HASH SHA256=87e9ecd2d2e0cb8fa35bf5a93ea6ca3999595ea4f0a4738ed1aac0a34cbd4da9
)
FetchContent_MakeAvailable(glew stb)
add_library(inspector-glew STATIC "${glew_SOURCE_DIR}/src/glew.c")
target_include_directories(inspector-glew SYSTEM PUBLIC "${glew_SOURCE_DIR}/include")
target_compile_definitions(inspector-glew PUBLIC GLEW_STATIC)
target_link_libraries(inspector-glew PUBLIC OpenGL::GL)

add_library(inspector-viewport src/viewport.cpp)
target_compile_definitions(inspector-viewport PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(inspector-viewport SYSTEM PRIVATE "${stb_SOURCE_DIR}")
target_link_libraries(inspector-viewport PUBLIC inspector-core inspector-glew)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
    URL https://codeload.github.com/glfw/glfw/tar.gz/refs/tags/3.4
    URL_HASH SHA256=c038d34200234d071fae9345bc455e4a8f2f544ab60150765d7704e08f3dac01
)
FetchContent_Declare(imgui
    URL https://codeload.github.com/ocornut/imgui/tar.gz/refs/tags/v1.91.9b
    URL_HASH SHA256=8e1bbc76c71d74fef2fb85db7e7ca8eba13d6a86623c54992b60162db554ffdb
)
FetchContent_MakeAvailable(glfw imgui)
add_library(inspector-imgui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp"
)
target_include_directories(inspector-imgui SYSTEM PUBLIC "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends")
target_link_libraries(inspector-imgui PUBLIC glfw OpenGL::GL)

add_library(inspector-desktop src/desktop.cpp src/desktop_panel.cpp)
target_compile_definitions(inspector-desktop PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(inspector-desktop PUBLIC inspector-viewport inspector-imgui PRIVATE comdlg32)

add_executable(gltf-inspector WIN32 src/main.cpp)
target_compile_definitions(gltf-inspector PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(gltf-inspector PRIVATE inspector-desktop shell32)
if(MINGW)
    target_link_options(gltf-inspector PRIVATE -municode -static)
endif()

install(TARGETS gltf-inspector RUNTIME DESTINATION ".")
install(FILES README.md LICENSE DESTINATION ".")
install(FILES docs/inspector-demo.gif DESTINATION docs)
install(DIRECTORY assets/fixtures DESTINATION assets FILES_MATCHING
        PATTERN "*.glb" PATTERN "*.py" PATTERN "LICENSE.md")
install(FILES "${cgltf_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME cgltf.txt)
install(FILES "${glm_SOURCE_DIR}/copying.txt" DESTINATION licenses RENAME glm.txt)
install(FILES "${glew_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses RENAME glew.txt)
install(FILES "${glfw_SOURCE_DIR}/LICENSE.md" DESTINATION licenses RENAME glfw.txt)
install(FILES "${imgui_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses RENAME imgui.txt)
install(FILES "${stb_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME stb.txt)

include(CTest)
if(BUILD_TESTING)
    add_executable(pose-test tests/pose_test.cpp)
    target_link_libraries(pose-test PRIVATE inspector-core)
    add_test(NAME pose-evaluation COMMAND pose-test "${CMAKE_CURRENT_SOURCE_DIR}/assets/fixtures")
    add_executable(compare-test tests/compare_test.cpp)
    target_link_libraries(compare-test PRIVATE inspector-core)
    add_test(NAME export-comparison COMMAND compare-test "${CMAKE_CURRENT_SOURCE_DIR}/assets/fixtures")
    add_test(NAME blender-export-comparison
             COMMAND compare-test "${CMAKE_CURRENT_SOURCE_DIR}/assets/fixtures/blender" --blender)
endif()
