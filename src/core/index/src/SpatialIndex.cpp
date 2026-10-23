#include <opencad2d/core/index/SpatialIndex.hpp>

namespace opencad2d::core::index {

void SpatialIndex::clear() noexcept {
    count_ = 0;
}

std::size_t SpatialIndex::size() const noexcept {
    return count_;
}

} // namespace opencad2d::core::index
