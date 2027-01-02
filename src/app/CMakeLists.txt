add_executable(pongocad_app WIN32
    src/main.cpp
)

target_link_libraries(pongocad_app
    PRIVATE
        PongoCAD::ui
        pongocad_warnings
        pongocad_sanitizers
)

target_compile_definitions(pongocad_app PRIVATE
    PONGOCAD_VERSION="${PROJECT_VERSION}"
    PONGOCAD_RELEASE_NAME="${PONGOCAD_RELEASE_NAME}"
)

if(WIN32)
    configure_file(pongocad.rc.in pongocad.rc @ONLY)
    # Next to the .rc file: windres cannot open paths with Polish letters.
    configure_file(icons/pongocad.ico pongocad.ico COPYONLY)
    if(MINGW)
        # windres runs "gcc" through cmd without quoting its folder, which
        # breaks on "C:/Program Files". Found through PATH, it needs no folder.
        cmake_path(GET CMAKE_CXX_COMPILER PARENT_PATH _compiler_dir)
        find_program(PONGOCAD_WINDRES windres HINTS "${_compiler_dir}" REQUIRED)
        add_custom_command(
            OUTPUT pongocad_rc.o
            COMMAND ${CMAKE_COMMAND} -E env --modify "PATH=path_list_prepend:${_compiler_dir}"
                "${PONGOCAD_WINDRES}" --preprocessor=gcc --preprocessor-arg=-E
                --preprocessor-arg=-xc-header --preprocessor-arg=-DRC_INVOKED
                pongocad.rc -O coff -o pongocad_rc.o
            DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/pongocad.rc" icons/pongocad.ico
            VERBATIM
        )
        target_sources(pongocad_app PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/pongocad_rc.o")
    else()
        enable_language(RC)
        target_sources(pongocad_app PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/pongocad.rc")
    endif()
endif()

if(WIN32)
    # PongoCAD.com beside PongoCAD.exe; a terminal takes it first.
    add_executable(pongocad_terminal src/terminal.cpp)
    target_link_libraries(pongocad_terminal PRIVATE pongocad_warnings)
    if(MINGW)
        target_link_options(pongocad_terminal PRIVATE -static-libgcc)
    endif()
    set_target_properties(pongocad_terminal PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
        OUTPUT_NAME PongoCAD
        SUFFIX .com
    )
    add_dependencies(pongocad_app pongocad_terminal)
endif()

if(TARGET pongocad_dwg)
    add_dependencies(pongocad_app pongocad_dwg)
endif()

# Put executable in the top-level build directory for convenience in CLion
set_target_properties(pongocad_app PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    OUTPUT_NAME PongoCAD
)

if(WIN32)
    # 1. Copy all dependent runtime DLLs (Qt6Core, Qt6Gui, Qt6Widgets, icu, pcre2, zlib, etc.)
    add_custom_command(TARGET pongocad_app POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:pongocad_app>
            $<TARGET_FILE_DIR:pongocad_app>
        COMMAND_EXPAND_LISTS
        COMMENT "Copying runtime DLLs for pongocad_app..."
    )

    # 2. Run windeployqt (if available) or copy Qt platform plugins (qwindows.dll / qwindowsd.dll)
    get_target_property(_qt_qmake_location Qt6::qmake IMPORTED_LOCATION)
    if(_qt_qmake_location)
        get_filename_component(_qt_bin_dir "${_qt_qmake_location}" DIRECTORY)
        get_filename_component(_qt_prefix_dir "${_qt_bin_dir}" DIRECTORY)

        find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin_dir}")
        if(WINDEPLOYQT_EXECUTABLE)
            add_custom_command(TARGET pongocad_app POST_BUILD
                COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                    --no-translations
                    --no-system-d3d-compiler
                    --no-opengl-sw
                    "$<TARGET_FILE:pongocad_app>"
                COMMENT "Running windeployqt on pongocad_app..."
            )
        endif()

        # All of them, not only qwindows: the tests run on qoffscreen, and without it Qt waits in a message box.
        # The first is where Qt itself says they are (share/qt6/plugins in MSYS2), the others are for vcpkg.
        foreach(_plugins_candidate
            "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}/platforms"
            "${_qt_prefix_dir}/Qt6/plugins/platforms"
            "${_qt_prefix_dir}/plugins/platforms"
            "${_qt_prefix_dir}/debug/Qt6/plugins/platforms"
            "${_qt_prefix_dir}/debug/plugins/platforms"
        )
            if(EXISTS "${_plugins_candidate}")
                add_custom_command(TARGET pongocad_app POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_directory
                        "${_plugins_candidate}"
                        "$<TARGET_FILE_DIR:pongocad_app>/platforms"
                    COMMENT "Copying Qt platform plugins from ${_plugins_candidate}..."
                )
            endif()
        endforeach()
    endif()
endif()
