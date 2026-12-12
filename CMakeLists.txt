cmake_minimum_required(VERSION 3.24)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

if(POLICY CMP0091)
  cmake_policy(SET CMP0091 NEW)
endif()

project(fuck_onedrive VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)

set(FETCHCONTENT_UPDATES_DISCONNECTED ON)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
  glfw
  GIT_REPOSITORY https://github.com/glfw/glfw.git
  GIT_TAG 7b6aead9fb88b3623e3b3725ebb42670cbe4c579
)

FetchContent_Declare(
  nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG db78ac1d7716f56fc9f1b030b715f872f93964e4
)

FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG dac07199cfd761113d966eb8ad739254e10df2fe
)

FetchContent_MakeAvailable(glfw nlohmann_json imgui)

add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)

target_include_directories(imgui
  PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
    ${glfw_SOURCE_DIR}/include
)

find_package(OpenGL REQUIRED)

add_library(recovery_core STATIC
  src/common.cpp
  src/onedrive_recovery.cpp
  src/onedrive_system.cpp
  src/sha256.cpp
)
target_include_directories(recovery_core PUBLIC src)
target_compile_definitions(recovery_core PUBLIC NOMINMAX UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_link_libraries(recovery_core PUBLIC nlohmann_json::nlohmann_json bcrypt ole32 shell32)
add_executable(fuck_onedrive WIN32 src/app.cpp src/app.h src/ui.cpp src/ui.h src/main.cpp src/windows.rc)
target_compile_definitions(fuck_onedrive PRIVATE APP_VERSION="${PROJECT_VERSION}")
target_link_libraries(fuck_onedrive PRIVATE recovery_core imgui glfw OpenGL::GL windowscodecs dwmapi)

if(MSVC)
  target_compile_options(recovery_core PUBLIC /W4 /EHsc /utf-8 /permissive-)
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(recovery_tests tests/recovery_tests.cpp)
  target_link_libraries(recovery_tests PRIVATE recovery_core)
  add_test(NAME recovery_sandbox COMMAND recovery_tests)
endif()
