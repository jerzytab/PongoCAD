add_library(microcad_core_commands STATIC
    src/Command.cpp
    src/Audit.cpp
    src/BlockAttributes.cpp
    src/BlockCommands.cpp
    src/FindText.cpp
    src/LayerCommands.cpp
    src/Paste.cpp
    src/Purge.cpp
    src/Renames.cpp
    src/LineText.cpp
    src/Openings.cpp
    src/Hyperlinks.cpp
    src/Images.cpp
    src/References.cpp
    src/SignObjects.hpp
    src/WidePipes.cpp
    src/Signs.cpp
    src/Slopes.cpp
)
add_library(MicroCAD::core_commands ALIAS microcad_core_commands)

target_include_directories(microcad_core_commands
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(microcad_core_commands
    PUBLIC
        MicroCAD::core_model
    PRIVATE
        MicroCAD::core_text
        microcad_warnings
        microcad_sanitizers
)
