add_library(pongocad_io_pdf STATIC
    src/Inflate.cpp
    src/PageDrawing.cpp
    src/PageShapes.cpp
    src/PdfObjects.cpp
)
add_library(PongoCAD::io_pdf ALIAS pongocad_io_pdf)

target_include_directories(pongocad_io_pdf
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_io_pdf
    PUBLIC
        PongoCAD::core_geometry
    PRIVATE
        pongocad_warnings
        pongocad_sanitizers
)
