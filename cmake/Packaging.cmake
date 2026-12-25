# Packages: an installer, a .zip to unpack and run, and the source code that
# the GPL asks for. All of them are made by make-release.cmd. See ADR 0018 and 0128.

set(_component MicroCAD)

install(TARGETS microcad_app
    RUNTIME DESTINATION . COMPONENT ${_component}
    BUNDLE DESTINATION . COMPONENT ${_component}
)
install(FILES LICENSE README.md DESTINATION . COMPONENT ${_component})
install(DIRECTORY licenses DESTINATION . COMPONENT ${_component})

if(WIN32)
    # Everything next to the program, so there is one obvious file to run.
    qt_generate_deploy_script(
        TARGET microcad_app
        OUTPUT_SCRIPT _deploy_script
        CONTENT "
qt_deploy_runtime_dependencies(
    EXECUTABLE MicroCAD.exe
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
            foreach(_file MicroCAD.exe libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
                execute_process(
                    COMMAND \"${CMAKE_STRIP}\" --strip-unneeded \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/\${_file}\"
                    COMMAND_ERROR_IS_FATAL ANY
                )
            endforeach()
        " COMPONENT ${_component})
    endif()
endif()

set(CPACK_PACKAGE_NAME MicroCAD)
set(CPACK_PACKAGE_VENDOR MicroCAD)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "A 2D CAD program")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://gitea.jerzytab.pl/jerzytab/MicroCAD")
set(CPACK_PACKAGE_DIRECTORY "${PROJECT_BINARY_DIR}/packages")
set(CPACK_PACKAGE_CHECKSUM SHA256)
set(CPACK_VERBATIM_VARIABLES ON)
# Only the program: not the libraries and headers of Catch2.
set(CPACK_INSTALL_CMAKE_PROJECTS "${PROJECT_BINARY_DIR};MicroCAD;${_component};/")
if(WIN32)
    set(CPACK_PACKAGE_FILE_NAME "MicroCAD-${PROJECT_VERSION}-win64")
endif()

set(CPACK_GENERATOR ZIP)

# The installer (cpack --preset installer) needs Inno Setup 6.
set(CPACK_PACKAGE_INSTALL_DIRECTORY MicroCAD)
set(CPACK_PACKAGE_EXECUTABLES MicroCAD MicroCAD)
set(CPACK_CREATE_DESKTOP_LINKS MicroCAD)
set(CPACK_RESOURCE_FILE_LICENSE "${PROJECT_SOURCE_DIR}/LICENSE")
set(CPACK_INNOSETUP_ARCHITECTURE x64)
set(CPACK_INNOSETUP_LANGUAGES english polish)
set(CPACK_INNOSETUP_PROGRAM_MENU_FOLDER .)
set(CPACK_INNOSETUP_USE_MODERN_WIZARD ON)
set(CPACK_INNOSETUP_ICON_FILE "${PROJECT_SOURCE_DIR}/src/app/icons/microcad.ico")
set(CPACK_INNOSETUP_RUN_EXECUTABLES MicroCAD)
set(CPACK_INNOSETUP_EXTRA_SCRIPTS "${PROJECT_SOURCE_DIR}/cmake/Installer.iss")
set(CPACK_INNOSETUP_CODE_FILES "${PROJECT_SOURCE_DIR}/cmake/InstallerLanguages.pas")
# Never to be changed: by it a newer version finds the installed one.
set(CPACK_INNOSETUP_SETUP_AppId "{{8FE497F8-FD3A-4D0C-876A-8B2673B4B303}")
# For one user without the password of an administrator, or for everybody.
set(CPACK_INNOSETUP_SETUP_PrivilegesRequired lowest)
set(CPACK_INNOSETUP_SETUP_PrivilegesRequiredOverridesAllowed dialog)
set(CPACK_INNOSETUP_SETUP_ChangesAssociations ON)
set(CPACK_INNOSETUP_SETUP_UninstallDisplayIcon "{app}\\MicroCAD.exe")

set(CPACK_SOURCE_GENERATOR ZIP)
set(CPACK_SOURCE_PACKAGE_FILE_NAME "MicroCAD-${PROJECT_VERSION}-source")
set(CPACK_SOURCE_INSTALLED_DIRECTORIES
    "${PROJECT_SOURCE_DIR}" /
)
# libdxfrw lies in a build folder, which is left out: SourceExtras.cmake adds it.
string(REGEX REPLACE "([][+.*()^$?|{}\\])" "\\\\\\1" _root "${PROJECT_SOURCE_DIR}")
configure_file(cmake/SourceExtras.cmake.in SourceExtras.cmake @ONLY)
set(CPACK_INSTALL_SCRIPTS "${PROJECT_BINARY_DIR}/SourceExtras.cmake")
set(CPACK_SOURCE_IGNORE_FILES
    "/\\.git/" "^${_root}/\\.(idea|vs|vscode|claude)/" "^${_root}/(build|out|Testing|ErrorReports|cmake-build-[^/]*)/"
    "/CMakeUserPresets\\.json$" "\\.user$"
)
include(CPack)
