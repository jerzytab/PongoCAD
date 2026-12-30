# pongocad-dwg: a program made of LibreDWG (GPL-3.0-or-later) that turns DWG into DXF and back. PongoCAD runs it to open
# and save DWG files. See ADR 0147. The released sources have no CMakeLists.txt, and only the part between DWG and DXF is wanted.
include(FetchContent)
# The source package carries it along.
if(EXISTS "${PROJECT_SOURCE_DIR}/third_party/libredwg/src/dwg.c")
    set(FETCHCONTENT_SOURCE_DIR_LIBREDWG "${PROJECT_SOURCE_DIR}/third_party/libredwg")
endif()
set(_version 0.15.9686)
FetchContent_Declare(
    libredwg
    URL https://github.com/LibreDWG/libredwg/releases/download/${_version}/libredwg-${_version}.tar.xz
    URL_HASH SHA256=5863836905c1557df765570d552fd814581f527f275c4b40266504b798814179
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    SOURCE_SUBDIR do-not-add-subdirectory
)
FetchContent_MakeAvailable(libredwg)
set(PONGOCAD_LIBREDWG_SOURCE_DIR "${libredwg_SOURCE_DIR}" CACHE INTERNAL "for the source package")

include(CheckIncludeFile)
include(CheckSymbolExists)
include(CheckTypeSize)
set(CMAKE_REQUIRED_DEFINITIONS -D_GNU_SOURCE)
foreach(_header alloca byteswap endian getopt libgen malloc sys/mman sys/param sys/time unistd winsock2)
    string(MAKE_C_IDENTIFIER "HAVE_${_header}_H" _name)
    string(TOUPPER ${_name} _name)
    check_include_file(${_header}.h ${_name})
endforeach()
check_symbol_exists(memmem string.h HAVE_MEMMEM)
check_symbol_exists(setenv stdlib.h HAVE_SETENV)
check_symbol_exists(strcasestr string.h HAVE_STRCASESTR)
check_symbol_exists(strnlen string.h HAVE_STRNLEN)
check_symbol_exists(wcsnlen wchar.h HAVE_WCSNLEN)
check_type_size(size_t SIZEOF_SIZE_T)
check_type_size(wchar_t SIZEOF_WCHAR_T)
unset(CMAKE_REQUIRED_DEFINITIONS)

set(_generated "${CMAKE_CURRENT_BINARY_DIR}/libredwg")
configure_file(config.h.in "${_generated}/src/config.h")
set(PACKAGE_VERSION ${_version})
configure_file("${libredwg_SOURCE_DIR}/src/version.c.in" "${_generated}/src/version.c" @ONLY)

set(_sources
    acds acis bits classes codepages common decode decode2 decode_r11 decode_r2007 downconvert dwg dwg_api
    dxfclasses dynapi encode encode2 encode_acds encode_r2007 free geom hash in_dxf logging mman objects out_dxf plugin print reedsolomon
)
list(TRANSFORM _sources REPLACE "(.+)" "${libredwg_SOURCE_DIR}/src/\\1.c")
add_executable(pongocad_dwg
    ${_sources}
    no_binary_dxf.c
    "${_generated}/src/version.c"
    converter.c
)
set_target_properties(pongocad_dwg PROPERTIES
    C_STANDARD 11
    LINKER_LANGUAGE C
    OUTPUT_NAME pongocad-dwg
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}" # beside PongoCAD, which looks for it there
)
target_include_directories(pongocad_dwg PRIVATE
    "${_generated}/src"
    "${libredwg_SOURCE_DIR}/include" "${libredwg_SOURCE_DIR}/src"
)
if(MSVC)
    target_compile_options(pongocad_dwg PRIVATE /w /utf-8)
else()
    # As LibreDWG itself is built: its code relies on the first three.
    target_compile_options(pongocad_dwg PRIVATE
        -fwrapv -fno-strict-aliasing -fno-delete-null-pointer-checks
        -fstack-protector-strong -ffunction-sections -fdata-sections -w
        -Os -g0 # also in debug builds: without it the program takes 50 MB
    )
    target_link_options(pongocad_dwg PRIVATE -fstack-protector-strong LINKER:--gc-sections -s)
    target_link_libraries(pongocad_dwg PRIVATE m ${CMAKE_DL_LIBS})
    if(MINGW)
        # So that it needs no libraries of the compiler beside it.
        target_link_options(pongocad_dwg PRIVATE -static)
    endif()
endif()
