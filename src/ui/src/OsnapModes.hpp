#pragma once

#include <microcad/core/snap/SnapEngine.hpp>
#include <microcad/ui/CadIcons.hpp>

#include <array>

namespace microcad::ui {

/// The kinds of points the cursor is drawn to, as they are listed for the user.
struct OsnapMode {
    CadIconId icon;
    const char* label;
    bool core::snap::SnapSettings::* flag;
};

inline constexpr std::array kOsnapModes{
    OsnapMode{CadIconId::OsnapEndpoint, "Punkt końcowy", &core::snap::SnapSettings::endpoint},
    OsnapMode{CadIconId::OsnapMidpoint, "Punkt symetrii", &core::snap::SnapSettings::midpoint},
    OsnapMode{CadIconId::OsnapCenter, "Środek", &core::snap::SnapSettings::center},
    OsnapMode{CadIconId::OsnapGeometricCenter, "Środek geometryczny", &core::snap::SnapSettings::geomCenter},
    OsnapMode{CadIconId::OsnapQuadrant, "Kwadrant", &core::snap::SnapSettings::quadrant},
    OsnapMode{CadIconId::OsnapIntersection, "Punkt przecięcia", &core::snap::SnapSettings::intersection},
    OsnapMode{CadIconId::OsnapExtension, "Przedłużenie", &core::snap::SnapSettings::extension},
    OsnapMode{CadIconId::OsnapPerpendicular, "Prostopadle", &core::snap::SnapSettings::perpendicular},
    OsnapMode{CadIconId::OsnapTangent, "Styczna", &core::snap::SnapSettings::tangent},
    OsnapMode{CadIconId::OsnapNearest, "Najbliższy punkt", &core::snap::SnapSettings::nearest},
    OsnapMode{CadIconId::OsnapNode, "Punkt", &core::snap::SnapSettings::node},
    OsnapMode{CadIconId::OsnapInsertion, "Punkt wstawienia", &core::snap::SnapSettings::insertion},
    OsnapMode{CadIconId::OsnapApparentIntersection, "Pozorne przecięcie", &core::snap::SnapSettings::apparentIntersection},
    OsnapMode{CadIconId::OsnapParallel, "Równolegle", &core::snap::SnapSettings::parallel},
};

/// The steps offered for polar tracking, in degrees.
inline constexpr std::array kPolarSteps{90, 45, 30, 23, 18, 15, 10, 5};

} // namespace microcad::ui
