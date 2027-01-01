add_library(pongocad_automation STATIC
    include/pongocad/automation/LispRun.hpp
    include/pongocad/automation/Macro.hpp
    include/pongocad/automation/LispTool.hpp
    include/pongocad/automation/PythonFinder.hpp
    include/pongocad/automation/ScriptDocument.hpp
    include/pongocad/automation/ScriptFiles.hpp
    include/pongocad/automation/ScriptLibrary.hpp
    include/pongocad/automation/ScriptRun.hpp
    include/pongocad/automation/ScriptTool.hpp
    src/LispRun.cpp
    src/Macro.cpp
    src/LispTool.cpp
    src/PythonFinder.cpp
    src/ScriptDocument.cpp
    src/ScriptLibrary.cpp
    src/ScriptRun.cpp
    src/ScriptTool.cpp
)
add_library(PongoCAD::automation ALIAS pongocad_automation)

set_target_properties(pongocad_automation PROPERTIES
    AUTOMOC ON
)

target_include_directories(pongocad_automation
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_automation
    PUBLIC
        PongoCAD::core_commands
        PongoCAD::core_model
        PongoCAD::lisp
        PongoCAD::tools
        Qt6::Core
    PRIVATE
        PongoCAD::core_text
        pongocad_warnings
        pongocad_sanitizers
)

# The Python side goes with the program and is unpacked for the interpreter.
qt_add_resources(pongocad_automation "automation_python"
    PREFIX "/automation"
    BASE python
    FILES python/run_script.py python/pongocad/__init__.py python/pongocad/_engine.py
)
