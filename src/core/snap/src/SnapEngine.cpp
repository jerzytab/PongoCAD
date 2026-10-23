#include <opencad2d/core/snap/SnapEngine.hpp>

namespace opencad2d::core::snap {

bool SnapEngine::isEnabled() const noexcept {
    return enabled_;
}

void SnapEngine::setEnabled(bool enabled) noexcept {
    enabled_ = enabled;
}

} // namespace opencad2d::core::snap
