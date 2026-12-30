#include <pongocad/io/dxf/ReferencePath.hpp>

#include <algorithm>
#include <cctype>
#include <string>
#include <system_error>

namespace pongocad::io::dxf {

namespace fs = std::filesystem;

namespace {

bool isThere(const fs::path& file) {
    std::error_code ec;
    return fs::is_regular_file(file, ec);
}

} // namespace

bool isDwg(const fs::path& file) {
    auto ext = file.extension().string();
    std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == ".dwg";
}

fs::path readableDrawing(const fs::path& file) {
    if (isDwg(file) && !isThere(file)) {
        for (const char* ext : {".dxf", ".pongo", ".mcad"}) {
            auto other = file;
            other.replace_extension(ext);
            if (isThere(other)) {
                return other;
            }
        }
    }
    return file;
}

fs::path referencePath(std::string_view written, const fs::path& folder) {
    std::string plain{written};
    std::ranges::replace(plain, '\\', '/');
    const fs::path path{std::u8string{plain.begin(), plain.end()}};
    const auto whole = (path.is_absolute() ? path : folder / path).lexically_normal();
    const auto beside = folder / path.filename();
    const auto readable = [](const fs::path& file) { return isThere(readableDrawing(file)); };
    return !readable(whole) && readable(beside) ? beside : whole;
}

} // namespace pongocad::io::dxf
