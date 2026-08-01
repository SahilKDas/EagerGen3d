cmake_minimum_required(VERSION 3.20)

project(EagerGen3D VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(EAGERGEN3D_BUILD_TESTS "Build lightweight unit tests" ON)

find_package(glfw3 3.3 REQUIRED)
find_package(OpenGL REQUIRED)

add_library(eager_core
    src/camera.cpp
    src/command_console.cpp
    src/noise.cpp
    src/terrain_generator.cpp
    src/visibility.cpp
    src/weather.cpp
    src/world.cpp
    src/mesher.cpp
    src/window.cpp
    src/gl_api.cpp
    src/renderer.cpp
)
target_include_directories(eager_core PUBLIC src)
target_compile_options(eager_core PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
    $<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive->
)

add_executable(eagergen3d src/main.cpp)
target_link_libraries(eager_core PUBLIC glfw OpenGL::GL)
target_link_libraries(eagergen3d PRIVATE eager_core)

if(EAGERGEN3D_BUILD_TESTS)
    enable_testing()
    add_executable(eager_tests tests/core_tests.cpp)
    target_link_libraries(eager_tests PRIVATE eager_core)
    target_compile_options(eager_tests PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-UNDEBUG>
        $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
    )
    add_test(NAME eager_core_tests COMMAND eager_tests)
endif()
