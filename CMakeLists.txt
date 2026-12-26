cmake_minimum_required(VERSION 3.10)

project(glvx LANGUAGES C CXX)
set (CMAKE_CXX_STANDARD 20)
# Emit compile_commands.json so clangd/editors get the right include paths
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(GLFW_BUILD_DOCS OFF CACHE INTERNAL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE INTERNAL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE INTERNAL "" FORCE)
set(GLFW_INSTALL OFF CACHE INTERNAL "" FORCE)

set(GLM_BUILD_TESTS OFF CACHE INTERNAL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE INTERNAL "" FORCE)

option(GLVX_BUILD_TESTS "Build GLVX tests" OFF)
option(GLVX_BUILD_SANDBOX "Build GLVX sandbox" OFF)

add_subdirectory(glfw)
add_subdirectory(glad)
add_subdirectory(glm)
# Freetype's CMake build enables dynamic HarfBuzz loading by default on
# Windows (FT_DYNAMIC_HARFBUZZ=ON), which makes the autofit module call
# LoadLibraryA("libharfbuzz-0.dll") at font initialization. The project ships
# no harfbuzz, so on machines where PATH contains a third-party copy (e.g.
# gnuplot's bin dir) that is unloadable, Windows shows an "entry point not
# found" dialog on every launch. HarfBuzz only refines OpenType auto-hinting,
# so disable it to keep the sandbox clean.
set(FT_DISABLE_HARFBUZZ ON CACHE INTERNAL "" FORCE)
add_subdirectory(freetype)

# Vendored dependencies are not kept warning-clean (freetype emits C4267/
# C4244 under MSVC); silence their warnings so the build log reflects only
# the project's own code, which compiles with /WX
if(MSVC)
    foreach(dep glfw glad glm freetype)
        target_compile_options(${dep} PRIVATE /W0)
    endforeach()
endif()

if(GLVX_BUILD_TESTS)
    add_subdirectory(glvx_tests)
endif()
if(GLVX_BUILD_SANDBOX)
    add_subdirectory(glvx_sandbox)
endif()

add_library(${PROJECT_NAME})
set(INCLUDE_DIR ${PROJECT_SOURCE_DIR}/include)
set(SRC_DIR ${PROJECT_SOURCE_DIR}/src)

# Prevent GLFW from auto-including OpenGL headers; we use glad instead
target_compile_definitions(${PROJECT_NAME} PRIVATE GLFW_INCLUDE_NONE)

target_sources(${PROJECT_NAME} PRIVATE
    ${SRC_DIR}/abstract_texture.cpp
    ${SRC_DIR}/angle.cpp
    ${SRC_DIR}/blend_mode.cpp
    ${SRC_DIR}/circle.cpp
    ${SRC_DIR}/color.cpp
    ${SRC_DIR}/convex_shape.cpp
    ${SRC_DIR}/cursor.cpp
    ${SRC_DIR}/drawable.cpp
    ${SRC_DIR}/glvx_common.cpp
    ${SRC_DIR}/font.cpp
    ${SRC_DIR}/image.cpp
    ${SRC_DIR}/keyboard.cpp
    ${SRC_DIR}/matrix.cpp
    ${SRC_DIR}/float_rect.cpp
    ${SRC_DIR}/mouse.cpp
    ${SRC_DIR}/rectangle.cpp
    ${SRC_DIR}/render_target.cpp
    ${SRC_DIR}/render_texture.cpp
    ${SRC_DIR}/shader.cpp
    ${SRC_DIR}/shape.cpp
    ${SRC_DIR}/text.cpp
    ${SRC_DIR}/texture.cpp
    ${SRC_DIR}/transform.cpp
    ${SRC_DIR}/transformable.cpp
    ${SRC_DIR}/utils.cpp
    ${SRC_DIR}/vector.cpp
    ${SRC_DIR}/vertex_array.cpp
    ${SRC_DIR}/vertex_buffer.cpp
    ${SRC_DIR}/uniform_buffer.cpp
    ${SRC_DIR}/view.cpp
    ${SRC_DIR}/window.cpp
)
target_include_directories(${PROJECT_NAME} PUBLIC
    ${INCLUDE_DIR}
)
if(WIN32)
    # glfw must be PUBLIC: glvx public headers (e.g. window.h) include <GLFW/glfw3.h>
    target_link_libraries(${PROJECT_NAME} PUBLIC glfw PRIVATE opengl32)
else()
    find_package(OpenGL REQUIRED)
    target_link_libraries(${PROJECT_NAME} PUBLIC glfw PRIVATE OpenGL::GL)
endif()
if(LINUX)
    # Cursor::loadSystemPixels reads icon bitmaps from the X cursor theme.
    target_link_libraries(${PROJECT_NAME} PRIVATE Xcursor X11)
endif()
target_link_libraries(${PROJECT_NAME} PUBLIC glad)
target_link_libraries(${PROJECT_NAME} PUBLIC glm::glm)
target_link_libraries(${PROJECT_NAME} PUBLIC freetype)

# Warnings as errors for the project's own targets (vendored deps excluded:
# freetype emits C4267/C4244 under MSVC and would break the build)
if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /WX)
endif()
