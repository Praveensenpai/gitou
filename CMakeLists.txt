cmake_minimum_required(VERSION 3.20)
project(gitou VERSION 0.1.7 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Fetch pinned stb_image.h once into build/deps with SHA-256 verification
set(STB_IMAGE_DIR "${CMAKE_BINARY_DIR}/deps")
set(STB_IMAGE_HEADER "${STB_IMAGE_DIR}/stb_image.h")
if(NOT EXISTS "${STB_IMAGE_HEADER}")
    file(MAKE_DIRECTORY "${STB_IMAGE_DIR}")
    file(DOWNLOAD
        "https://raw.githubusercontent.com/nothings/stb/1da9ade1e66195252114f5da497f244704a6c58d/stb_image.h"
        "${STB_IMAGE_HEADER}"
        EXPECTED_HASH SHA256=dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020
        TLS_VERIFY ON
    )
endif()

set(GITOU_SOURCES
    src/main.cpp
    src/gl_loader.cpp
    src/vn_script.cpp
    src/vn_script_check.cpp
    src/vn_state.cpp
    src/text_renderer.cpp
    src/renderer.cpp
    src/audio.cpp
    src/ui_core.cpp
    src/ui_update.cpp
    src/ui_input.cpp
    src/ui_widgets.cpp
    src/ui_screens.cpp
    src/ui_overlays.cpp
)

if(WIN32)
    add_executable(gitou WIN32 ${GITOU_SOURCES})
else()
    add_executable(gitou ${GITOU_SOURCES})
endif()

target_include_directories(gitou PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${STB_IMAGE_DIR}
)

target_compile_definitions(gitou PRIVATE GITOU_VERSION="${PROJECT_VERSION}")

if(WIN32)
    find_package(SDL3 CONFIG REQUIRED)
    find_package(Freetype REQUIRED)
    find_package(OpenGL REQUIRED)
    target_link_libraries(gitou PRIVATE
        SDL3::SDL3
        Freetype::Freetype
        OpenGL::GL
    )
    if(MSVC)
        target_compile_options(gitou PRIVATE /W4 /utf-8 /permissive-)
    else()
        target_compile_options(gitou PRIVATE -Wall -Wextra -Wpedantic)
    endif()
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL3 REQUIRED IMPORTED_TARGET sdl3)
    pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)
    pkg_check_modules(GL REQUIRED IMPORTED_TARGET gl)
    target_link_libraries(gitou PRIVATE
        PkgConfig::SDL3
        PkgConfig::FREETYPE
        PkgConfig::GL
    )
    target_compile_options(gitou PRIVATE -Wall -Wextra -Wpedantic)
    if(UNIX AND NOT APPLE)
        target_link_options(gitou PRIVATE "-Wl,-rpath,\$ORIGIN")
    endif()
endif()
