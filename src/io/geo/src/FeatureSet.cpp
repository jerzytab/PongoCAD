#include <pongocad/io/geo/FeatureSet.hpp>

namespace pongocad::io::geo {

core::geometry::BoundingBox Feature::boundingBox() const noexcept {
    core::geometry::BoundingBox box;
    for (const auto& part : parts) {
        for (const auto& p : part) {
            box.expandToInclude(p);
        }
    }
    return box;
}

} // namespace pongocad::io::geo
