#pragma once

#include <pongocad/core/geometry/Vec2.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::geodesy {

/// A system of coordinates on a plane, from the EPSG list.
struct SystemInfo {
    std::string code{}; ///< "EPSG:2178"
    std::string name{};
    std::string area{}; ///< where it is used, in English
};

/// Those in use, by name; the Polish ones come first.
[[nodiscard]] std::vector<SystemInfo> projectedSystems();
/// Also of the ones no longer in use; nullopt for unknown codes and those that are not on a plane.
[[nodiscard]] std::optional<SystemInfo> findSystem(std::string_view code);

/// Whether a point of a drawing lies where the system is used, or not far from there. Also when that is not known.
[[nodiscard]] bool isUsedAt(std::string_view code, double metresPerUnit, const core::geometry::Vec2& point);

/// Takes points from one system to another: X to the east, Y to the north.
class Conversion {
public:
    /// `metresPerUnit`: of the drawing, the same before and after. nullopt when there is no way between the systems.
    [[nodiscard]] static std::optional<Conversion> between(std::string_view from, std::string_view to, double metresPerUnit);

    Conversion(Conversion&&) noexcept;
    Conversion& operator=(Conversion&&) noexcept;
    ~Conversion();

    /// nullopt for points too far from where one of the systems is used.
    [[nodiscard]] std::optional<core::geometry::Vec2> operator()(const core::geometry::Vec2& point) const;
    /// Of the way taken for the last point, in metres; nullopt when it is not known.
    [[nodiscard]] std::optional<double> accuracy() const;

private:
    struct Parts;
    explicit Conversion(std::unique_ptr<Parts> parts) noexcept;

    std::unique_ptr<Parts> parts_;
};

} // namespace pongocad::geodesy
