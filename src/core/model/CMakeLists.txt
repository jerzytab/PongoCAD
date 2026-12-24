add_library(microcad_core_model STATIC
    src/Annotations.cpp
    src/Associations.cpp
    src/Block.cpp
    src/BlockAlignment.cpp
    src/BlockParameters.cpp
    src/BlockTies.cpp
    src/CopiedTies.cpp
    src/BlockFormulas.cpp
    src/ConstraintSolver.cpp
    src/Calculator.cpp
    src/Document.cpp
    src/DrawOrder.cpp
    src/EditGeometry.cpp
    src/Fields.cpp
    src/HatchBoundary.cpp
    src/LayerHistory.cpp
    src/LayerState.cpp
    src/Layout.cpp
    src/Measure.cpp
    src/Names.hpp
    src/RasterImage.cpp
    src/References.cpp
    src/Regions.cpp
    src/SeenThrough.cpp
    src/SelectionSet.cpp
    src/SlopeStrokes.cpp
    src/Stretch.cpp
    src/Ucs.cpp
    src/Units.cpp
)
add_library(MicroCAD::core_model ALIAS microcad_core_model)

target_include_directories(microcad_core_model
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(microcad_core_model
    PUBLIC
        MicroCAD::core_geometry
        MicroCAD::core_index
    PRIVATE
        MicroCAD::core_text
        microcad_warnings
        microcad_sanitizers
)
