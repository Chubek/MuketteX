cmake_minimum_required(VERSION 3.16)

project(
    MuketteX
    VERSION 0.1.0
    DESCRIPTION "Terminal Markdown pager"
    LANGUAGES C CXX
)

include(GNUInstallDirs)

add_executable(
    mukettex
    src/mukettex.c
    src/glob_loader.cpp
    src/parsing_routines.c
    src/terminal_routines.c
    third_party/md4c/src/md4c.c
    third_party/globpp/source/glob.cpp
)

target_compile_features(mukettex PRIVATE c_std_11)
set_target_properties(mukettex PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
set_target_properties(
    mukettex
    PROPERTIES
        C_EXTENSIONS OFF
)

target_include_directories(
    mukettex
    PRIVATE
        "${PROJECT_SOURCE_DIR}/src"
        "${PROJECT_SOURCE_DIR}/third_party/klib"
        "${PROJECT_SOURCE_DIR}/third_party/md4c/src"
        "${PROJECT_SOURCE_DIR}/third_party/termbox2"
        "${PROJECT_SOURCE_DIR}/third_party/globpp/include"
)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(
        mukettex
        PRIVATE
            -Wall
            -Wextra
            -Wpedantic
    )
elseif(MSVC)
    target_compile_options(mukettex PRIVATE /W4)
endif()

install(
    TARGETS mukettex
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)
