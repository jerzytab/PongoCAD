add_library(microcad_core_text STATIC
    src/PolishConsole.cpp
    src/PolishHelp.cpp
    src/PolishMessages.cpp
    src/PolishWindows.cpp
    src/Language.cpp
)
add_library(MicroCAD::core_text ALIAS microcad_core_text)

target_include_directories(microcad_core_text
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(microcad_core_text
    PRIVATE
        microcad_warnings
        microcad_sanitizers
)
