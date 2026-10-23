#pragma once

#include <opencad2d/core/model/Ids.hpp>

#include <cstddef>

namespace opencad2d::core::index {

class SpatialIndex {
public:
    SpatialIndex() = default;

    void clear() noexcept;
    [[nodiscard]] std::size_t size() const noexcept;

private:
    std::size_t count_{0};
};

} // namespace opencad2d::core::index
