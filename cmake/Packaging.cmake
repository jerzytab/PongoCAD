# Packages: a .zip to unpack and run, and the source code that the GPL asks
# for. No installer yet. See ADR 0018.
#   cmake --preset package && cmake --build --preset package
#   cpack --preset package && cpack --preset package-source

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
    DEPLOY_TOOL_OPTIONS --no-system-d3d-compiler --no-opengl-sw --no-network
        --skip-plugin-types generic,networkinformation,tls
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
    endif()
endif()

set(CPACK_PACKAGE_NAME MicroCAD)
set(CPACK_PACKAGE_VENDOR MicroCAD)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Edytor CAD 2D")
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
    "/\\.git/" "^${_root}/\\.(idea|vs|vscode|claude)/" "^${_root}/(build|out|Testing|cmake-build-[^/]*)/"
    "/CMakeUserPresets\\.json$" "\\.user$"
)
include(CPack)
