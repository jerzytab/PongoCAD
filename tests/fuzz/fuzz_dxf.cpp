// Damaged DXF files must be refused or read in part, not crash the program.
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    // The reader takes only files. One for each process, because many run at a time.
    static const auto file = std::filesystem::temp_directory_path() / ("pongocad-fuzz-" + std::to_string(::getpid()) + ".dxf");
    std::ofstream{file, std::ios::binary}.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    if (const auto read = pongocad::io::dxf::makeDxfReader()->readFile(file)) {
        // The writers go through everything that was read.
        static_cast<void>(pongocad::io::native::serialize(read->document));
        static_cast<void>(pongocad::io::dxf::makeDxfWriter()->writeFile(read->document, file));
    }
    std::filesystem::remove(file);
    return 0;
}
