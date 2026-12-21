#pragma once

#include <opencad2d/core/model/Entity.hpp>

namespace opencad2d::io::dxf {

/// AutoCAD Color Index (1-255) to RGB, using the standard AutoCAD palette.
/// Out-of-range indices give white.
[[nodiscard]] core::model::ColorRgb aciToRgb(int aci) noexcept;

/// The ACI whose RGB is nearest; exact colours map back to an index whose
/// aciToRgb() is identical.
[[nodiscard]] int nearestAci(const core::model::ColorRgb& color) noexcept;

/// True when the colour is exactly one of the 255 ACI colours.
[[nodiscard]] bool isAciColor(const core::model::ColorRgb& color) noexcept;

} // namespace opencad2d::io::dxf
