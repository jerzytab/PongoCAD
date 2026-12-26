add_library(pongocad_io_package STATIC
    src/Marketplace.cpp
    src/Package.cpp
    src/PackageLibrary.cpp
)
add_library(PongoCAD::io_package ALIAS pongocad_io_package)

target_include_directories(pongocad_io_package
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_io_package
    PUBLIC
        PongoCAD::core_model
        Qt6::Core
    PRIVATE
        PongoCAD::core_text
        PongoCAD::core_commands
        PongoCAD::io_native
        pongocad_warnings
        pongocad_sanitizers
)
