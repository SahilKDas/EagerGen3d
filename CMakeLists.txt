cmake_minimum_required(VERSION 3.20)

project(EagerGen3D VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(EAGERGEN3D_BUILD_TESTS "Build lightweight unit tests" ON)

find_package(glfw3 3.3 REQUIRED)
find_package(Vulkan REQUIRED)
find_program(EAGERGEN3D_GLSLC NAMES glslc HINTS "$ENV{VULKAN_SDK}/Bin" REQUIRED)

set(EAGERGEN3D_SHADER_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(EAGERGEN3D_SHADERS
    shaders/terrain.vert
    shaders/terrain.frag
    shaders/weather.vert
    shaders/weather.frag
    shaders/ui.vert
    shaders/ui.frag
)
set(EAGERGEN3D_SPIRV)
foreach(SHADER IN LISTS EAGERGEN3D_SHADERS)
    get_filename_component(SHADER_NAME "${SHADER}" NAME)
    set(SPIRV "${EAGERGEN3D_SHADER_OUTPUT_DIR}/${SHADER_NAME}.spv")
    add_custom_command(
        OUTPUT "${SPIRV}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${EAGERGEN3D_SHADER_OUTPUT_DIR}"
        COMMAND "${EAGERGEN3D_GLSLC}" --target-env=vulkan1.3 -O
                "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER}" -o "${SPIRV}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER}"
        VERBATIM
    )
    list(APPEND EAGERGEN3D_SPIRV "${SPIRV}")
endforeach()
add_custom_target(eager_shaders ALL DEPENDS ${EAGERGEN3D_SPIRV})

add_library(eager_core
    src/camera.cpp
    src/command_console.cpp
    src/mesh_arena.cpp
    src/noise.cpp
    src/terrain_generator.cpp
    src/visibility.cpp
    src/weather.cpp
    src/world.cpp
    src/mesher.cpp
    src/window.cpp
    src/renderer.cpp
)
target_include_directories(eager_core PUBLIC src)
target_compile_definitions(eager_core PRIVATE EAGERGEN3D_SHADER_DIR="${EAGERGEN3D_SHADER_OUTPUT_DIR}")
target_compile_options(eager_core PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
    $<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive->
)
set_source_files_properties(src/renderer.cpp PROPERTIES COMPILE_OPTIONS
    "$<$<CXX_COMPILER_ID:GNU,Clang>:-Wno-missing-field-initializers>"
)

add_executable(eagergen3d src/main.cpp)
add_dependencies(eagergen3d eager_shaders)
target_link_libraries(eager_core PUBLIC glfw Vulkan::Vulkan)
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
