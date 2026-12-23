add_library(microcad_io_package STATIC
    src/Marketplace.cpp
    src/Package.cpp
    src/PackageLibrary.cpp
)
add_library(MicroCAD::io_package ALIAS microcad_io_package)

target_include_directories(microcad_io_package
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(microcad_io_package
    PUBLIC
        MicroCAD::core_model
        Qt6::Core
    PRIVATE
        MicroCAD::core_text
        MicroCAD::core_commands
        MicroCAD::io_native
        microcad_warnings
        microcad_sanitizers
)
