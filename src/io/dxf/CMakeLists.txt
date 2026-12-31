# libdxfrw (GPL-2.0-or-later, from LibreCAD) is fetched at a pinned commit and
# built from its sources: its own CMakeLists needs CMake < 4 and forces -Werror.
# Only DxfAdapter.cpp includes it (see CLAUDE.md: DXF behind IDxfReader/IDxfWriter).
include(FetchContent)
# The source package carries it along.
if(EXISTS "${PROJECT_SOURCE_DIR}/third_party/libdxfrw/src/libdxfrw.cpp")
    set(FETCHCONTENT_SOURCE_DIR_LIBDXFRW "${PROJECT_SOURCE_DIR}/third_party/libdxfrw")
endif()
FetchContent_Declare(
    libdxfrw
    GIT_REPOSITORY https://github.com/LibreCAD/libdxfrw.git
    GIT_TAG d73a25c61fa6b7f41000b38b4b4c8b32ed4e2fd1 # tag LC2.2.0
    SOURCE_SUBDIR do-not-add-subdirectory
)
FetchContent_MakeAvailable(libdxfrw)
set(PONGOCAD_LIBDXFRW_SOURCE_DIR "${libdxfrw_SOURCE_DIR}" CACHE INTERNAL "for the source package")

add_library(pongocad_libdxfrw STATIC
    ${libdxfrw_SOURCE_DIR}/src/intern/drw_dbg.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/drw_textcodec.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/dwgbuffer.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/dwgreader.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/dwgreader15.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/dwgreader18.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/dwgreader21.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/dwgreader24.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/dwgreader27.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/dwgutil.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/dxfreader.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/dxfwriter.cpp
    ${libdxfrw_SOURCE_DIR}/src/intern/rscodec.cpp
    ${libdxfrw_SOURCE_DIR}/src/drw_base.cpp
    ${libdxfrw_SOURCE_DIR}/src/drw_classes.cpp
    ${libdxfrw_SOURCE_DIR}/src/drw_entities.cpp
    ${libdxfrw_SOURCE_DIR}/src/drw_header.cpp
    ${libdxfrw_SOURCE_DIR}/src/drw_objects.cpp
    ${libdxfrw_SOURCE_DIR}/src/libdwgr.cpp
    ${libdxfrw_SOURCE_DIR}/src/libdxfrw.cpp
)
set_target_properties(pongocad_libdxfrw PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
# Third-party code: our warning policy does not apply to it.
target_compile_options(pongocad_libdxfrw PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-w> $<$<CXX_COMPILER_ID:MSVC>:/w>)
if(PONGOCAD_BUILD_FUZZERS)
    # Of a hatch with an edge before its first loop it reads a flag that was never set. The edge is dropped either way.
    target_compile_options(pongocad_libdxfrw PRIVATE -fno-sanitize=bool)
endif()
target_include_directories(pongocad_libdxfrw SYSTEM PUBLIC ${libdxfrw_SOURCE_DIR}/src)

add_library(pongocad_io_dxf STATIC
    src/AciColors.cpp
    src/DxfAdapter.cpp
    src/DxfAnnotations.cpp
    src/DxfAttributes.cpp
    src/DxfConstraints.cpp
    src/DxfDrawingConstraints.cpp
    src/DxfDynamicBlocks.cpp
    src/DxfLayerStates.cpp
    src/DxfObjectData.cpp
    src/DxfLineMarks.cpp
    src/DxfMultileaders.cpp
    src/DxfMultilines.cpp
    src/DxfPdfUnderlays.cpp
    src/DxfReferences.cpp
    src/DxfRegions.cpp
    src/DxfTables.cpp
    src/DxfUnknown.cpp
    src/DxfText.cpp
    src/DxfForDwg.cpp
    src/DxfForDwg.hpp
    src/DxfFromDwg.cpp
    src/DxfFromDwg.hpp
    src/DxfGroups.cpp
    src/DxfHyperlinks.cpp
    src/DxfUcs.cpp
    src/DxfViewLayers.cpp
    src/DxfWidths.cpp
    src/DxfWipeouts.cpp
    src/DxfRoundDimensions.cpp
    src/DxfDimensionBreaks.cpp
    src/DxfImages.cpp
    src/DxfImages.hpp
    src/ReferencePath.cpp
)
add_library(PongoCAD::io_dxf ALIAS pongocad_io_dxf)

# DxfAdapter.cpp has more sections than a usual Windows object file can hold.
if(MINGW)
    set_source_files_properties(src/DxfAdapter.cpp PROPERTIES COMPILE_OPTIONS "-Wa,-mbig-obj")
elseif(MSVC)
    set_source_files_properties(src/DxfAdapter.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
endif()

target_include_directories(pongocad_io_dxf
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_io_dxf
    PUBLIC
        PongoCAD::core_model
    PRIVATE
        PongoCAD::core_text
        pongocad_libdxfrw
        pongocad_warnings
        pongocad_sanitizers
)
