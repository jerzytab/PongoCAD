add_library(microcad_automation STATIC
    include/microcad/automation/PythonFinder.hpp
    include/microcad/automation/ScriptDocument.hpp
    include/microcad/automation/ScriptFiles.hpp
    include/microcad/automation/ScriptLibrary.hpp
    include/microcad/automation/ScriptRun.hpp
    include/microcad/automation/ScriptTool.hpp
    src/PythonFinder.cpp
    src/ScriptDocument.cpp
    src/ScriptLibrary.cpp
    src/ScriptRun.cpp
    src/ScriptTool.cpp
)
add_library(MicroCAD::automation ALIAS microcad_automation)

set_target_properties(microcad_automation PROPERTIES
    AUTOMOC ON
)

target_include_directories(microcad_automation
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(microcad_automation
    PUBLIC
        MicroCAD::core_commands
        MicroCAD::core_model
        MicroCAD::tools
        Qt6::Core
    PRIVATE
        MicroCAD::core_text
        microcad_warnings
        microcad_sanitizers
)

# The Python side goes with the program and is unpacked for the interpreter.
qt_add_resources(microcad_automation "automation_python"
    PREFIX "/automation"
    BASE python
    FILES python/run_script.py python/microcad/__init__.py python/microcad/_engine.py
)
