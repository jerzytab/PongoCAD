# Programs that feed the readers of files with damaged data until something breaks (ADR 0135).
foreach(_name drawing dxf packages pdf geo)
    add_executable(pongocad_fuzz_${_name} fuzz_${_name}.cpp)
    target_link_libraries(pongocad_fuzz_${_name} PRIVATE
        PongoCAD::io_native PongoCAD::io_dxf PongoCAD::io_package PongoCAD::io_patterns PongoCAD::io_pdf PongoCAD::io_geo pongocad_warnings
    )
    target_link_options(pongocad_fuzz_${_name} PRIVATE -fsanitize=fuzzer)
endforeach()
