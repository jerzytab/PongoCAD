// The other files that come from strangers: packages, the list of the Marketplace, linetypes, patterns and shapes.
#include <pongocad/io/package/Marketplace.hpp>
#include <pongocad/io/package/Package.hpp>
#include <pongocad/io/patterns/PatternFile.hpp>
#include <pongocad/io/patterns/ShapeFile.hpp>

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    namespace package = pongocad::io::package;
    namespace patterns = pongocad::io::patterns;
    const std::string_view text{reinterpret_cast<const char*>(data), size};
    static_cast<void>(package::deserialize(text));
    static_cast<void>(package::readMarketIndex(text));
    static_cast<void>(patterns::readLinetypes(text, {}));
    static_cast<void>(patterns::readHatchPatterns(text));
    static_cast<void>(patterns::readShapes(text));
    return 0;
}
