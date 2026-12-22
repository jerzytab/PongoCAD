add_executable(microcad_app WIN32
    src/main.cpp
)

target_link_libraries(microcad_app
    PRIVATE
        MicroCAD::ui
        microcad_warnings
        microcad_sanitizers
)

target_compile_definitions(microcad_app PRIVATE MICROCAD_VERSION="${PROJECT_VERSION}")

qt_add_resources(microcad_app "app_icon"
    PREFIX "/app"
    BASE icons
    FILES icons/microcad.ico
)
if(WIN32)
    configure_file(microcad.rc.in microcad.rc @ONLY)
    # Next to the .rc file: windres cannot open paths with Polish letters.
    configure_file(icons/microcad.ico microcad.ico COPYONLY)
    if(MINGW)
        # windres runs "gcc" through cmd without quoting its folder, which
        # breaks on "C:/Program Files". Found through PATH, it needs no folder.
        cmake_path(GET CMAKE_CXX_COMPILER PARENT_PATH _compiler_dir)
        find_program(MICROCAD_WINDRES windres HINTS "${_compiler_dir}" REQUIRED)
        add_custom_command(
            OUTPUT microcad_rc.o
            COMMAND ${CMAKE_COMMAND} -E env --modify "PATH=path_list_prepend:${_compiler_dir}"
                "${MICROCAD_WINDRES}" --preprocessor=gcc --preprocessor-arg=-E
                --preprocessor-arg=-xc-header --preprocessor-arg=-DRC_INVOKED
                microcad.rc -O coff -o microcad_rc.o
            DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/microcad.rc" icons/microcad.ico
            VERBATIM
        )
        target_sources(microcad_app PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/microcad_rc.o")
    else()
        enable_language(RC)
        target_sources(microcad_app PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/microcad.rc")
    endif()
endif()

# Put executable in the top-level build directory for convenience in CLion
set_target_properties(microcad_app PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    OUTPUT_NAME MicroCAD
)

if(WIN32)
    # 1. Copy all dependent runtime DLLs (Qt6Core, Qt6Gui, Qt6Widgets, icu, pcre2, zlib, etc.)
    add_custom_command(TARGET microcad_app POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:microcad_app>
            $<TARGET_FILE_DIR:microcad_app>
        COMMAND_EXPAND_LISTS
        COMMENT "Copying runtime DLLs for microcad_app..."
    )

    # 2. Run windeployqt (if available) or copy Qt platform plugins (qwindows.dll / qwindowsd.dll)
    get_target_property(_qt_qmake_location Qt6::qmake IMPORTED_LOCATION)
    if(_qt_qmake_location)
        get_filename_component(_qt_bin_dir "${_qt_qmake_location}" DIRECTORY)
        get_filename_component(_qt_prefix_dir "${_qt_bin_dir}" DIRECTORY)

        find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin_dir}")
        if(WINDEPLOYQT_EXECUTABLE)
            add_custom_command(TARGET microcad_app POST_BUILD
                COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                    --no-translations
                    --no-system-d3d-compiler
                    --no-opengl-sw
                    "$<TARGET_FILE:microcad_app>"
                COMMENT "Running windeployqt on microcad_app..."
            )
        endif()

        # Also support vcpkg layout where plugins live in Qt6/plugins/platforms or plugins/platforms
        foreach(_plugins_candidate
            "${_qt_prefix_dir}/Qt6/plugins/platforms"
            "${_qt_prefix_dir}/plugins/platforms"
            "${_qt_prefix_dir}/debug/Qt6/plugins/platforms"
            "${_qt_prefix_dir}/debug/plugins/platforms"
        )
            if(EXISTS "${_plugins_candidate}")
                add_custom_command(TARGET microcad_app POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_directory
                        "${_plugins_candidate}"
                        "$<TARGET_FILE_DIR:microcad_app>/platforms"
                    COMMENT "Copying Qt platform plugins from ${_plugins_candidate}..."
                )
            endif()
        endforeach()
    endif()
endif()
