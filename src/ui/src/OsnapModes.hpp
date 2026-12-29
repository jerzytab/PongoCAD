#pragma once

#include <pongocad/core/snap/SnapEngine.hpp>
#include <pongocad/tools/SnapWords.hpp>
#include <pongocad/ui/CadIcons.hpp>

#include <QString>

#include <array>

namespace pongocad::ui {

/// The kinds of points the cursor is drawn to, as they are listed for the user.
struct OsnapMode {
    CadIconId icon;
    const char* label;
    bool core::snap::SnapSettings::* flag;
};

inline constexpr std::array kOsnapModes{
    OsnapMode{CadIconId::OsnapEndpoint, "Endpoint", &core::snap::SnapSettings::endpoint},
    OsnapMode{CadIconId::OsnapMidpoint, "Midpoint", &core::snap::SnapSettings::midpoint},
    OsnapMode{CadIconId::OsnapCenter, "Center", &core::snap::SnapSettings::center},
    OsnapMode{CadIconId::OsnapGeometricCenter, "Geometric Center", &core::snap::SnapSettings::geomCenter},
    OsnapMode{CadIconId::OsnapQuadrant, "Quadrant", &core::snap::SnapSettings::quadrant},
    OsnapMode{CadIconId::OsnapIntersection, "Intersection", &core::snap::SnapSettings::intersection},
    OsnapMode{CadIconId::OsnapExtension, "Extension", &core::snap::SnapSettings::extension},
    OsnapMode{CadIconId::OsnapPerpendicular, "Perpendicular", &core::snap::SnapSettings::perpendicular},
    OsnapMode{CadIconId::OsnapTangent, "Tangent", &core::snap::SnapSettings::tangent},
    OsnapMode{CadIconId::OsnapNearest, "Nearest", &core::snap::SnapSettings::nearest},
    OsnapMode{CadIconId::OsnapNode, "Point", &core::snap::SnapSettings::node},
    OsnapMode{CadIconId::OsnapInsertion, "Insertion", &core::snap::SnapSettings::insertion},
    OsnapMode{CadIconId::OsnapApparentIntersection, "Apparent intersection", &core::snap::SnapSettings::apparentIntersection},
    OsnapMode{CadIconId::OsnapParallel, "Parallel", &core::snap::SnapSettings::parallel},
};

/// The name of the points, or of snapping to none.
[[nodiscard]] QString osnapLabel(tools::SnapFlag flag);

/// The steps offered for polar tracking, in degrees.
inline constexpr std::array kPolarSteps{90, 45, 30, 23, 18, 15, 10, 5};

} // namespace pongocad::ui
