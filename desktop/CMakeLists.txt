cmake_minimum_required(VERSION 3.16)
project(facerobots_desktop LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# raylib 6.2 (static, MIT licence) is downloaded and built by CMake. No WSL, no vcpkg, no system packages.
include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/6.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(raylib)

# The game rules are shared with the terminal version in ../cpp/src.
set(LOGIC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../cpp/src)

add_executable(facerobots
    src/main_gui.cpp
    src/render_gui.cpp
    ${LOGIC_DIR}/game_core.cpp
    ${LOGIC_DIR}/game_combat.cpp
    ${LOGIC_DIR}/landscape.cpp
)
target_include_directories(facerobots PRIVATE src ${LOGIC_DIR})
target_link_libraries(facerobots PRIVATE raylib)

# Remember the repo's images/ folder, so the game still finds the graphics when it runs from the
# Visual Studio build tree (out/build/x64-Debug/...), where the folder is many levels up.
get_filename_component(FR_IMAGES_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../images" ABSOLUTE)
target_compile_definitions(facerobots PRIVATE FR_REPO_IMAGES_DIR="${FR_IMAGES_DIR}")

if(MSVC)
    target_compile_options(facerobots PRIVATE /utf-8 /W3)
else()
    target_compile_options(facerobots PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Copy the original graphics next to the program, so it runs from anywhere.
add_custom_command(TARGET facerobots POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/../images
            $<TARGET_FILE_DIR:facerobots>/images
)
