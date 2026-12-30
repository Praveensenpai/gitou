cmake_minimum_required(VERSION 3.20)
project(gitou VERSION 0.1.4 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(GITOU_SOURCES
    src/main.cpp
    src/gl_loader.cpp
    src/vn_script.cpp
    src/vn_state.cpp
    src/text_renderer.cpp
    src/renderer.cpp
    src/audio.cpp
    src/ui.cpp
)

if(WIN32)
    add_executable(gitou WIN32 ${GITOU_SOURCES})
else()
    add_executable(gitou ${GITOU_SOURCES})
endif()

target_include_directories(gitou PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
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
