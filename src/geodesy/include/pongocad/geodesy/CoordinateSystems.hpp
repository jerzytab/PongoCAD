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

/// What a file of a map says about its system: a code such as "EPSG:2178", or a description in WKT. The code is empty when
/// the system is on none of the lists, and also of systems in degrees; nullopt when it cannot be understood.
[[nodiscard]] std::optional<SystemInfo> describeSystem(std::string_view description);

/// A description for files that other programs read.
struct SystemWords {
    std::string name{};
    std::string wkt{};  ///< as QGIS and most of the others write it
    std::string esri{}; ///< as ArcGIS does; it goes beside a shapefile
};
[[nodiscard]] std::optional<SystemWords> wordsOf(std::string_view code);

/// Whether a point of a drawing lies where the system is used, or not far from there. Also when that is not known.
[[nodiscard]] bool isUsedAt(std::string_view code, double metresPerUnit, const core::geometry::Vec2& point);

/// Whether coordinates in GML have the north first. Programs often write them in the other order than the file says, so the
/// first point, as it is written, decides when it lies where the system is used in one order only. `byStandard`: by what
/// the file says, the order is that of the system itself.
[[nodiscard]] bool isNorthFirst(std::string_view code, bool byStandard, const core::geometry::Vec2& first);

/// Whether that is the order of the system itself.
[[nodiscard]] bool hasNorthFirst(std::string_view code);

/// Takes points from one system to another: X to the east, Y to the north.
class Conversion {
public:
    /// `metresPerUnit`: of the drawing, the same before and after. nullopt when there is no way between the systems.
    [[nodiscard]] static std::optional<Conversion> between(std::string_view from, std::string_view to, double metresPerUnit);

    /// From coordinates as they are in a file, also in degrees, to those of a drawing. `description`: see describeSystem().
    [[nodiscard]] static std::optional<Conversion> fromFile(std::string_view description, std::string_view to, double metresPerUnit);

    Conversion(Conversion&&) noexcept;
    Conversion& operator=(Conversion&&) noexcept;
    ~Conversion();

    /// nullopt for points too far from where one of the systems is used.
    [[nodiscard]] std::optional<core::geometry::Vec2> operator()(const core::geometry::Vec2& point) const;
    /// The other way.
    [[nodiscard]] std::optional<core::geometry::Vec2> back(const core::geometry::Vec2& point) const;
    /// Of the way taken for the last point, in metres; nullopt when it is not known.
    [[nodiscard]] std::optional<double> accuracy() const;

private:
    struct Parts;
    explicit Conversion(std::unique_ptr<Parts> parts) noexcept;

    std::unique_ptr<Parts> parts_;
};

} // namespace pongocad::geodesy
