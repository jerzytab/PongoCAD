cmake_minimum_required(VERSION 3.25)

project(PongoCAD
    VERSION 0.2.0
    DESCRIPTION "Desktop 2D CAD Editor in C++23 and Qt 6 with DXF support"
    LANGUAGES C CXX
)
set(PONGOCAD_RELEASE_NAME "Aquaeductus") # shown beside the version while the program starts

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(PONGOCAD_BUILD_TESTS "Build unit and integration tests" ON)
option(PONGOCAD_BUILD_APP "Build GUI application (requires Qt 6)" ON)
option(PONGOCAD_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(PONGOCAD_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(PONGOCAD_BUILD_FUZZERS "Build the programs that look for crashes in the readers of files (needs Clang)" OFF)

if(PONGOCAD_BUILD_FUZZERS)
    # For everything, also libdxfrw: it reads the file first.
    add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
    add_compile_definitions(_GLIBCXX_ASSERTIONS)
endif()

# Common compiler warnings target
add_library(pongocad_warnings INTERFACE)
if(MSVC)
    target_compile_options(pongocad_warnings INTERFACE
        /W4
        /permissive-
        /Zc:__cplusplus
        /utf-8
    )
    if(PONGOCAD_WARNINGS_AS_ERRORS)
        target_compile_options(pongocad_warnings INTERFACE /WX)
    endif()
else()
    target_compile_options(pongocad_warnings INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Wsign-conversion
        -Wnon-virtual-dtor
        -Wold-style-cast
        -Woverloaded-virtual
    )
    if(PONGOCAD_WARNINGS_AS_ERRORS)
        target_compile_options(pongocad_warnings INTERFACE -Werror)
    endif()
endif()

# Sanitizers target
add_library(pongocad_sanitizers INTERFACE)
if(PONGOCAD_ENABLE_SANITIZERS)
    if(MSVC)
        target_compile_options(pongocad_sanitizers INTERFACE /fsanitize=address)
    else()
        target_compile_options(pongocad_sanitizers INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(pongocad_sanitizers INTERFACE -fsanitize=address,undefined)
        target_compile_definitions(pongocad_sanitizers INTERFACE _GLIBCXX_ASSERTIONS)
    endif()
endif()

# Core modules (pure C++23 STL, no Qt dependency)
add_subdirectory(src/core/text)
add_subdirectory(src/core/geometry)
add_subdirectory(src/core/model)
add_subdirectory(src/core/commands)
add_subdirectory(src/core/index)
add_subdirectory(src/core/snap)

# Tools module (pure C++23 state machines)
add_subdirectory(src/tools)

# AutoLISP (pure C++23)
add_subdirectory(src/lisp)

# IO & UI & App (Qt 6 dependent)
if(PONGOCAD_BUILD_APP)
    find_package(Qt6 COMPONENTS Core Gui Network Widgets PrintSupport Svg REQUIRED)
    # Pages of PDF files as underlays. Not every system has it, and the rest works without it.
    find_package(Qt6 QUIET OPTIONAL_COMPONENTS Pdf)
    qt_standard_project_setup()

    add_subdirectory(src/geodesy)
    add_subdirectory(src/io/native)
    if(NOT PONGOCAD_BUILD_FUZZERS)
        add_subdirectory(src/io/dwg)
    endif()
    add_subdirectory(src/io/dxf)
    add_subdirectory(src/io/package)
    add_subdirectory(src/io/patterns)
    add_subdirectory(src/io/pdf)
    add_subdirectory(src/io/geo)
    add_subdirectory(src/automation)
    add_subdirectory(src/assistant)
    add_subdirectory(src/ui)
    add_subdirectory(src/app)
    if(NOT PONGOCAD_BUILD_FUZZERS) # which need no packages nor what goes only there
        include(cmake/Packaging.cmake)
    endif()
endif()

# Tests
if(PONGOCAD_BUILD_TESTS)
    enable_testing()
    find_package(Catch2 3 CONFIG QUIET)
    if(NOT Catch2_FOUND)
        include(FetchContent)
        FetchContent_Declare(
            Catch2
            GIT_REPOSITORY https://github.com/catchorg/Catch2.git
            GIT_TAG fa43b77429ba76c462b1898d6cd2f2d7a9416b14 # v3.7.1
        )
        FetchContent_MakeAvailable(Catch2)
        list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    endif()
    include(CTest)
    include(Catch)

    add_subdirectory(tests)
endif()
if(PONGOCAD_BUILD_FUZZERS)
    add_subdirectory(tests/fuzz)
endif()
