add_library(pongocad_core_text STATIC
    src/PolishConsole.cpp
    src/PolishHelp.cpp
    src/PolishMessages.cpp
    src/PolishWindows.cpp
    src/Language.cpp
)
add_library(PongoCAD::core_text ALIAS pongocad_core_text)

target_include_directories(pongocad_core_text
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_core_text
    PRIVATE
        pongocad_warnings
        pongocad_sanitizers
)
