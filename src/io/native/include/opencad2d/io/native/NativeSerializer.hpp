#pragma once

#include <opencad2d/core/model/Document.hpp>

#include <cstdint>

namespace opencad2d::io::native {

inline constexpr std::uint32_t kCurrentSchemaVersion = 1;

class NativeSerializer {
public:
    NativeSerializer() = default;
};

} // namespace opencad2d::io::native
