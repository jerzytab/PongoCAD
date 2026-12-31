# PROJ (MIT) and SQLite (public domain), which holds its list of coordinate systems. Both are built from pinned
# sources, so that every package has the same list, and the list is a part of the program. See ADR 0149.
include(FetchContent)
# The source package carries them along.
if(EXISTS "${PROJECT_SOURCE_DIR}/third_party/proj/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_PROJ "${PROJECT_SOURCE_DIR}/third_party/proj")
    set(FETCHCONTENT_SOURCE_DIR_SQLITE "${PROJECT_SOURCE_DIR}/third_party/sqlite")
endif()
FetchContent_Declare(sqlite
    URL https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip
    URL_HASH SHA256=c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782
    DOWNLOAD_EXTRACT_TIMESTAMP ON
)
FetchContent_Declare(proj
    URL https://download.osgeo.org/proj/proj-9.9.1.tar.gz
    URL_HASH SHA256=26b62002f5ab5c8b0ea77172b7dcff32e01a69b080e473f3a3b8bf2de5e23fc6
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(sqlite)
set(PONGOCAD_SQLITE_SOURCE_DIR "${sqlite_SOURCE_DIR}" CACHE INTERNAL "for the source package")

find_package(Threads REQUIRED)
add_library(pongocad_sqlite STATIC EXCLUDE_FROM_ALL "${sqlite_SOURCE_DIR}/sqlite3.c")
target_include_directories(pongocad_sqlite SYSTEM PUBLIC "$<BUILD_INTERFACE:${sqlite_SOURCE_DIR}>")
# PROJ describes how to install itself, which never happens, and wants to know the same of what it needs.
install(TARGETS pongocad_sqlite EXPORT targets COMPONENT never EXCLUDE_FROM_ALL)
target_compile_definitions(pongocad_sqlite PRIVATE SQLITE_OMIT_LOAD_EXTENSION SQLITE_DQS=0 SQLITE_ENABLE_RTREE)
target_link_libraries(pongocad_sqlite PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
# Makes the list while PongoCAD is built, and goes nowhere else.
add_executable(pongocad_sqlite_shell EXCLUDE_FROM_ALL "${sqlite_SOURCE_DIR}/shell.c")
target_link_libraries(pongocad_sqlite_shell PRIVATE pongocad_sqlite)
target_compile_definitions(pongocad_sqlite_shell PRIVATE SQLITE_OMIT_LOAD_EXTENSION)
set_target_properties(pongocad_sqlite_shell PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools" OUTPUT_NAME sqlite3)
if(MINGW)
    target_link_options(pongocad_sqlite_shell PRIVATE -static)
elseif(UNIX)
    target_link_libraries(pongocad_sqlite_shell PRIVATE m)
endif()
if(NOT MSVC)
    target_compile_options(pongocad_sqlite PRIVATE -w)
    target_compile_options(pongocad_sqlite_shell PRIVATE -w)
endif()

# PROJ looks for an installed SQLite; this is where it finds ours. In a function, as its settings are for it alone.
function(pongocad_add_proj)
    foreach(_name SQLite3 SQLite)
        if(NOT TARGET ${_name}::SQLite3)
            add_library(${_name}::SQLite3 ALIAS pongocad_sqlite)
        endif()
    endforeach()
    set(EXE_SQLITE3 "${CMAKE_BINARY_DIR}/tools/sqlite3${CMAKE_EXECUTABLE_SUFFIX}" CACHE INTERNAL "")
    set(SQLite3_INCLUDE_DIR "${sqlite_SOURCE_DIR}" CACHE INTERNAL "")
    set(SQLite3_LIBRARY pongocad_sqlite CACHE INTERNAL "")
    set(ENABLE_TIFF OFF CACHE INTERNAL "")
    set(ENABLE_CURL OFF CACHE INTERNAL "") # it never connects to anything
    set(NLOHMANN_JSON_ORIGIN internal CACHE INTERNAL "")
    set(EMBED_RESOURCE_FILES ON CACHE INTERNAL "")
    set(USE_ONLY_EMBEDDED_RESOURCE_FILES ON CACHE INTERNAL "")
    set(EMBED_PROJ_DATA_PATH OFF CACHE INTERNAL "")
    foreach(_app CCT CS2CS GEOD GIE PROJ PROJINFO PROJSYNC)
        set(BUILD_${_app} OFF CACHE INTERNAL "")
    endforeach()
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(BUILD_TESTING OFF)
    set(BUILD_SHARED_LIBS OFF)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_C_STANDARD 99)
    set(PROJ_C_WARN_FLAGS "" CACHE INTERNAL "")
    set(PROJ_CXX_WARN_FLAGS "" CACHE INTERNAL "")
    FetchContent_MakeAvailable(proj)
    add_dependencies(generate_proj_db pongocad_sqlite_shell)
    if(NOT MSVC)
        target_compile_options(proj PRIVATE -w -Os -g0) # as it is, it would be a third of a debug build
    endif()
    set(PONGOCAD_PROJ_SOURCE_DIR "${proj_SOURCE_DIR}" CACHE INTERNAL "for the source package")
endfunction()
pongocad_add_proj()
