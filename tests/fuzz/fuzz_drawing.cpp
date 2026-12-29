// Damaged .pongo drawings must be refused, not crash the program.
#include <pongocad/io/native/NativeSerializer.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    namespace native = pongocad::io::native;
    const auto drawing = native::deserialize({reinterpret_cast<const char*>(data), size});
    if (!drawing) {
        return 0;
    }
    // Whatever opens must also open after saving: otherwise the work of the user is lost.
    if (const auto again = native::deserialize(native::serialize(*drawing)); !again) {
        std::fprintf(stderr, "ERROR: does not open after saving: %s\n", again.error().message.c_str());
        std::abort();
    }
    return 0;
}
