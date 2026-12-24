add_library(microcad_core_snap STATIC
    src/SnapEngine.cpp
    src/TouchingCircle.cpp
    src/TouchingLine.cpp
    src/Tracking.cpp
)
add_library(MicroCAD::core_snap ALIAS microcad_core_snap)

target_include_directories(microcad_core_snap
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(microcad_core_snap
    PUBLIC
        MicroCAD::core_model
        MicroCAD::core_index
    PRIVATE
        microcad_warnings
        microcad_sanitizers
)
