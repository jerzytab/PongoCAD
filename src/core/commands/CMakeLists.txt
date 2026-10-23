add_library(opencad2d_core_commands STATIC
    src/Command.cpp
)
add_library(OpenCAD2D::core_commands ALIAS opencad2d_core_commands)

target_include_directories(opencad2d_core_commands
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(opencad2d_core_commands
    PUBLIC
        OpenCAD2D::core_model
    PRIVATE
        opencad2d_warnings
        opencad2d_sanitizers
)
