# Packages: an installer, a .zip to unpack and run, and the source code that
# the GPL asks for. All of them are made by make-release.cmd. See ADR 0018 and 0128.

set(_component PongoCAD)

if(UNIX AND NOT APPLE)
    # Where Linux looks for programs, their icons and the files they open.
    set_target_properties(pongocad_app PROPERTIES OUTPUT_NAME pongocad)
    # Qt adds libraries of OpenGL that PongoCAD does not use and not every system has.
    target_link_options(pongocad_app PRIVATE LINKER:--as-needed)
    install(TARGETS pongocad_app RUNTIME DESTINATION bin COMPONENT ${_component})
    # Not a command for users, so not in bin.
    install(TARGETS pongocad_dwg RUNTIME DESTINATION lib/pongocad COMPONENT ${_component})
    install(FILES LICENSE DESTINATION share/licenses/pongocad COMPONENT ${_component})
    install(DIRECTORY licenses/ DESTINATION share/licenses/pongocad COMPONENT ${_component})
    install(FILES README.md packaging/linux/copyright DESTINATION share/doc/pongocad COMPONENT ${_component})
    install(FILES packaging/linux/pongocad.desktop DESTINATION share/applications COMPONENT ${_component})
    install(FILES packaging/linux/pongocad.xml DESTINATION share/mime/packages COMPONENT ${_component})
    foreach(_side 16 24 48 256)
        install(FILES src/ui/icons/logo/pongocad_${_side}.png
            DESTINATION share/icons/hicolor/${_side}x${_side}/apps RENAME pongocad.png COMPONENT ${_component}
        )
    endforeach()
else()
    install(TARGETS pongocad_app
        RUNTIME DESTINATION . COMPONENT ${_component}
        BUNDLE DESTINATION . COMPONENT ${_component}
    )
    install(TARGETS pongocad_dwg RUNTIME DESTINATION . COMPONENT ${_component})
    if(TARGET pongocad_terminal)
        install(TARGETS pongocad_terminal RUNTIME DESTINATION . COMPONENT ${_component})
    endif()
    install(FILES LICENSE README.md DESTINATION . COMPONENT ${_component})
    install(DIRECTORY licenses DESTINATION . COMPONENT ${_component})
endif()

if(WIN32)
    # Everything next to the program, so there is one obvious file to run.
    qt_generate_deploy_script(
        TARGET pongocad_app
        OUTPUT_SCRIPT _deploy_script
        CONTENT "
qt_deploy_runtime_dependencies(
    EXECUTABLE PongoCAD.exe
    BIN_DIR .
    LIB_DIR .
    PLUGINS_DIR .
    NO_TRANSLATIONS
    NO_COMPILER_RUNTIME
    DEPLOY_TOOL_OPTIONS --no-system-d3d-compiler --no-opengl-sw
        --skip-plugin-types generic,networkinformation
)
")
    install(SCRIPT "${_deploy_script}" COMPONENT ${_component})
    if(MINGW)
        # Of the compiler used here, not the older one Qt was built with.
        cmake_path(GET CMAKE_CXX_COMPILER PARENT_PATH _compiler_dir)
        install(FILES
            "${_compiler_dir}/libgcc_s_seh-1.dll"
            "${_compiler_dir}/libstdc++-6.dll"
            "${_compiler_dir}/libwinpthread-1.dll"
            DESTINATION . COMPONENT ${_component}
        )
        # Data for debuggers, a third of the size of everything.
        install(CODE "
            foreach(_file PongoCAD.exe libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
                execute_process(
                    COMMAND \"${CMAKE_STRIP}\" --strip-unneeded \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/\${_file}\"
                    COMMAND_ERROR_IS_FATAL ANY
                )
            endforeach()
        " COMPONENT ${_component})
    endif()
endif()

set(CPACK_PACKAGE_NAME PongoCAD)
set(CPACK_PACKAGE_VENDOR PongoCAD)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "A 2D CAD program")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/jerzytab/PongoCAD")
set(CPACK_PACKAGE_DIRECTORY "${PROJECT_BINARY_DIR}/packages")
set(CPACK_PACKAGE_CHECKSUM SHA256)
set(CPACK_VERBATIM_VARIABLES ON)
# Only the program: not the libraries and headers of Catch2.
set(CPACK_INSTALL_CMAKE_PROJECTS "${PROJECT_BINARY_DIR};PongoCAD;${_component};/")
if(WIN32)
    set(CPACK_PACKAGE_FILE_NAME "PongoCAD-${PROJECT_VERSION}-win64")
endif()

set(CPACK_GENERATOR ZIP)

# The packages for Linux (make-release-linux.sh). They take Qt from the system.
if(UNIX AND NOT APPLE)
    set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
    set(CPACK_STRIP_FILES ON) # without data for debuggers
endif()
set(CPACK_DEBIAN_PACKAGE_NAME pongocad)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "PongoCAD authors")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION "2D CAD program\nPongoCAD draws and edits 2D drawings, and reads and writes DXF files. It opens DWG files too.")
set(CPACK_DEBIAN_PACKAGE_SECTION graphics)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# Scripts, more kinds of pictures and windows without X11.
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "python3, qt6-image-formats-plugins, qt6-wayland")
set(CPACK_RPM_PACKAGE_NAME pongocad)
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_RPM_PACKAGE_RELEASE_DIST ON)
set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-or-later")
set(CPACK_RPM_PACKAGE_GROUP "Applications/Engineering")
set(CPACK_RPM_PACKAGE_DESCRIPTION "PongoCAD draws and edits 2D drawings, and reads and writes DXF files.")
# Scripts, more kinds of pictures and windows without X11.
set(CPACK_RPM_PACKAGE_RECOMMENDS "python3, qt6-qtimageformats, qt6-qtwayland")
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    /usr/share/applications /usr/share/doc /usr/share/icons /usr/share/icons/hicolor
    /usr/share/icons/hicolor/16x16 /usr/share/icons/hicolor/16x16/apps /usr/share/icons/hicolor/24x24 /usr/share/icons/hicolor/24x24/apps
    /usr/share/icons/hicolor/48x48 /usr/share/icons/hicolor/48x48/apps /usr/share/icons/hicolor/256x256 /usr/share/icons/hicolor/256x256/apps
    /usr/share/licenses /usr/share/mime /usr/share/mime/packages
)

# The installer (cpack --preset installer) needs Inno Setup 6.
set(CPACK_PACKAGE_INSTALL_DIRECTORY PongoCAD)
set(CPACK_PACKAGE_EXECUTABLES PongoCAD PongoCAD)
set(CPACK_CREATE_DESKTOP_LINKS PongoCAD)
set(CPACK_RESOURCE_FILE_LICENSE "${PROJECT_SOURCE_DIR}/LICENSE")
set(CPACK_INNOSETUP_ARCHITECTURE x64)
set(CPACK_INNOSETUP_LANGUAGES english polish)
set(CPACK_INNOSETUP_PROGRAM_MENU_FOLDER .)
set(CPACK_INNOSETUP_USE_MODERN_WIZARD ON)
set(CPACK_INNOSETUP_ICON_FILE "${PROJECT_SOURCE_DIR}/src/app/icons/pongocad.ico")
set(CPACK_INNOSETUP_RUN_EXECUTABLES PongoCAD)
set(CPACK_INNOSETUP_EXTRA_SCRIPTS "${PROJECT_SOURCE_DIR}/cmake/Installer.iss")
set(CPACK_INNOSETUP_CODE_FILES "${PROJECT_SOURCE_DIR}/cmake/InstallerLanguages.pas")
# Never to be changed: by it a newer version finds the installed one.
set(CPACK_INNOSETUP_SETUP_AppId "{{95476255-ACF8-479D-A018-CA8A5E068BD9}")
# For one user without the password of an administrator, or for everybody.
set(CPACK_INNOSETUP_SETUP_PrivilegesRequired lowest)
set(CPACK_INNOSETUP_SETUP_PrivilegesRequiredOverridesAllowed dialog)
set(CPACK_INNOSETUP_SETUP_ChangesAssociations ON)
set(CPACK_INNOSETUP_SETUP_UninstallDisplayIcon "{app}\\PongoCAD.exe")

set(CPACK_SOURCE_GENERATOR ZIP)
set(CPACK_SOURCE_PACKAGE_FILE_NAME "PongoCAD-${PROJECT_VERSION}-source")
set(CPACK_SOURCE_INSTALLED_DIRECTORIES
    "${PROJECT_SOURCE_DIR}" /
)
# libdxfrw, LibreDWG, PROJ and SQLite lie in a build folder, which is left out: SourceExtras.cmake adds them.
string(REGEX REPLACE "([][+.*()^$?|{}\\])" "\\\\\\1" _root "${PROJECT_SOURCE_DIR}")
configure_file(cmake/SourceExtras.cmake.in SourceExtras.cmake @ONLY)
set(CPACK_INSTALL_SCRIPTS "${PROJECT_BINARY_DIR}/SourceExtras.cmake")
set(CPACK_SOURCE_IGNORE_FILES
    "/\\.git/" "^${_root}/\\.(idea|vs|vscode|claude)/" "^${_root}/(build|out|Testing|ErrorReports|cmake-build-[^/]*)/"
    "/CMakeUserPresets\\.json$" "\\.user$"
)
include(CPack)
