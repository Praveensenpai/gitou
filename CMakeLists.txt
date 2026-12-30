cmake_minimum_required(VERSION 3.20)
project(fourth_beacon VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL3 REQUIRED IMPORTED_TARGET sdl3)
pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)
pkg_check_modules(GL REQUIRED IMPORTED_TARGET gl)

add_executable(fourth-beacon
    src/main.cpp
    src/vn_script.cpp
    src/vn_state.cpp
    src/text_renderer.cpp
    src/renderer.cpp
    src/audio.cpp
    src/ui.cpp
)

target_include_directories(fourth-beacon PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

target_link_libraries(fourth-beacon PRIVATE
    PkgConfig::SDL3
    PkgConfig::FREETYPE
    PkgConfig::GL
)

target_compile_options(fourth-beacon PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

if(UNIX AND NOT APPLE)
    target_link_options(fourth-beacon PRIVATE "-Wl,-rpath,\$ORIGIN")
endif()
