#pragma once

#include <microcad/core/geometry/Dashes.hpp>
#include <microcad/core/model/Ids.hpp>

#include <array>
#include <string>
#include <vector>

namespace microcad::core::model {

/// Linetype of an entity: an entry of Document::linetypes(), or its layer's.
struct LinetypeId {
    std::uint32_t value{0};

    [[nodiscard]] static constexpr LinetypeId byLayer() noexcept { return LinetypeId{0}; }
    [[nodiscard]] static constexpr LinetypeId continuous() noexcept { return LinetypeId{1}; }
    [[nodiscard]] constexpr bool isByLayer() const noexcept { return value == 0; }
    [[nodiscard]] constexpr bool operator==(const LinetypeId&) const noexcept = default;
};

/// Sizes in drawing units; without dashes: continuous.
struct Linetype {
    LinetypeId id{};
    std::string name;
    std::string description;
    geometry::LinePattern pattern;
};

/// Lineweight in hundredths of a millimetre, as in DXF.
struct Lineweight {
    int hundredths{kByLayer};

    static constexpr int kByLayer = -1;
    static constexpr int kDefault = -3;
    /// What "Default" means (LWDEFAULT).
    static constexpr int kDefaultHundredths = 25;

    [[nodiscard]] static constexpr Lineweight byLayer() noexcept { return Lineweight{kByLayer}; }
    [[nodiscard]] static constexpr Lineweight standard() noexcept { return Lineweight{kDefault}; }
    [[nodiscard]] constexpr bool isByLayer() const noexcept { return hundredths == kByLayer; }
    [[nodiscard]] constexpr bool operator==(const Lineweight&) const noexcept = default;
};

/// The only widths DXF and AutoCAD know.
inline constexpr std::array kLineweights{
    0, 5, 9, 13, 15, 18, 20, 25, 30, 35, 40, 50, 53, 60, 70, 80, 90, 100, 106, 120, 140, 158, 200, 211,
};

/// What newly drawn objects get (CELTYPE, CELWEIGHT) and the scale of all
/// patterns (LTSCALE).
struct LineSettings {
    LinetypeId linetype{};
    Lineweight lineweight{};
    double linetypeScale{1.0};
};

} // namespace microcad::core::model
