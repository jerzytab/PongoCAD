add_library(pongocad_core_commands STATIC
    src/Command.cpp
    src/Audit.cpp
    src/BlockAttributes.cpp
    src/BlockCommands.cpp
    src/Compare.cpp
    src/DataCommands.cpp
    src/FindText.cpp
    src/LayerCommands.cpp
    src/MapConversion.cpp
    src/Notes.cpp
    src/Paste.cpp
    src/Purge.cpp
    src/Repeats.cpp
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
    src/TableMatcher.hpp
    src/Tables.cpp
)
add_library(PongoCAD::core_commands ALIAS pongocad_core_commands)

target_include_directories(pongocad_core_commands
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_core_commands
    PUBLIC
        PongoCAD::core_model
    PRIVATE
        PongoCAD::core_text
        pongocad_warnings
        pongocad_sanitizers
)
