add_executable(opencad2d_app WIN32
    src/main.cpp
)

target_link_libraries(opencad2d_app
    PRIVATE
        OpenCAD2D::ui
        opencad2d_warnings
        opencad2d_sanitizers
)

# Put executable in the top-level build directory for convenience in CLion
set_target_properties(opencad2d_app PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

if(WIN32)
    # 1. Copy all dependent runtime DLLs (Qt6Core, Qt6Gui, Qt6Widgets, icu, pcre2, zlib, etc.)
    add_custom_command(TARGET opencad2d_app POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:opencad2d_app>
            $<TARGET_FILE_DIR:opencad2d_app>
        COMMAND_EXPAND_LISTS
        COMMENT "Copying runtime DLLs for opencad2d_app..."
    )

    # 2. Run windeployqt (if available) or copy Qt platform plugins (qwindows.dll / qwindowsd.dll)
    get_target_property(_qt_qmake_location Qt6::qmake IMPORTED_LOCATION)
    if(_qt_qmake_location)
        get_filename_component(_qt_bin_dir "${_qt_qmake_location}" DIRECTORY)
        get_filename_component(_qt_prefix_dir "${_qt_bin_dir}" DIRECTORY)

        find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin_dir}")
        if(WINDEPLOYQT_EXECUTABLE)
            add_custom_command(TARGET opencad2d_app POST_BUILD
                COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                    --no-translations
                    --no-system-d3d-compiler
                    --no-opengl-sw
                    "$<TARGET_FILE:opencad2d_app>"
                COMMENT "Running windeployqt on opencad2d_app..."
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
                add_custom_command(TARGET opencad2d_app POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_directory
                        "${_plugins_candidate}"
                        "$<TARGET_FILE_DIR:opencad2d_app>/platforms"
                    COMMENT "Copying Qt platform plugins from ${_plugins_candidate}..."
                )
            endif()
        endforeach()
    endif()
endif()
