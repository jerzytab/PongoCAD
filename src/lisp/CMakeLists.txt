add_library(pongocad_lisp STATIC
    include/pongocad/lisp/Drawing.hpp
    include/pongocad/lisp/Host.hpp
    include/pongocad/lisp/Interpreter.hpp
    include/pongocad/lisp/Patterns.hpp
    include/pongocad/lisp/Value.hpp
    src/Conversions.cpp
    src/CurveFunctions.cpp
    src/DrawingFunctions.cpp
    src/FileFunctions.cpp
    src/Interpreter.cpp
    src/ListFunctions.cpp
    src/Machine.cpp
    src/Machine.hpp
    src/NumberFunctions.cpp
    src/ObjectFilter.cpp
    src/ObjectFunctions.cpp
    src/Printer.cpp
    src/Reader.cpp
    src/Reader.hpp
    src/SpecialForms.cpp
    src/SystemFunctions.cpp
    src/TextFunctions.cpp
    src/TextPattern.cpp
    src/TextPattern.hpp
    src/Utf8.hpp
    src/Value.cpp
)
add_library(PongoCAD::lisp ALIAS pongocad_lisp)

target_include_directories(pongocad_lisp
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_lisp
    PRIVATE
        pongocad_warnings
        pongocad_sanitizers
)
