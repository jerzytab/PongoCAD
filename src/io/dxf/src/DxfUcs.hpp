#pragma once

// The user coordinate system in DXF: libdxfrw skips the table of the named
// ones, always writes an unturned view of the world and hides group 51 of dimensions.

#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Ucs.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pongocad::io::dxf {

struct RawUcs {
    core::model::UcsState state{};
    std::size_t tilted{0}; ///< how many were left out, as they are not in the plane of the drawing
};

/// ASCII DXF only. `decoded` turns a name of the file into UTF-8.
[[nodiscard]] RawUcs ucsIn(const std::string& dxf, const std::function<std::string(std::string_view)>& decoded);

/// Dimension::level of the dimensions that have one, by handles.
[[nodiscard]] std::unordered_map<std::uint64_t, core::geometry::Angle> dimensionLevelsIn(const std::string& dxf);
/// The group for the common part of a DIMENSION; empty for the world.
[[nodiscard]] std::string dimensionLevelGroup(core::geometry::Angle level);

/// The records of the table UCS; the first one gets the handle `first`.
[[nodiscard]] std::string ucsRecords(const std::vector<core::model::NamedUcs>& named, std::uint64_t first);

/// Document::viewRotation() from the active VPORT.
[[nodiscard]] core::geometry::Angle viewRotationIn(const std::string& dxf);

/// The views of the model from the table VIEW; those of sheets do not tell their layout.
[[nodiscard]] std::vector<core::model::NamedView> viewsIn(
    const std::string& dxf, const std::function<std::string(std::string_view)>& decoded
);
/// The records of that table; the first one gets the handle `first`.
[[nodiscard]] std::string viewRecords(const std::vector<core::model::NamedView>& views, std::uint64_t first);

/// Document::screenParts() and namedScreenParts() from the table VPORT. Views that
/// are not from above, and frames that do not fit together, are left out whole.
struct RawScreenParts {
    std::vector<core::model::ScreenPart> current{}; ///< empty: one
    std::vector<core::model::NamedScreenParts> named{};
};
[[nodiscard]] RawScreenParts screenPartsIn(const std::string& dxf, const std::function<std::string(std::string_view)>& decoded);
/// How many records screenPartRecords() makes.
[[nodiscard]] std::size_t screenPartCount(const core::model::Document& document);
/// The records of that table but for the first one, which libdxfrw writes; the
/// first one here gets the handle `first`.
[[nodiscard]] std::string screenPartRecords(const core::model::Document& document, std::uint64_t first);

/// What the active VPORT should say of the drawing: its UCS, and the view of
/// the part of the screen worked in. When there is one part, it has all of the
/// model in it, turned as it was left.
class ActiveView {
public:
    explicit ActiveView(const core::model::Document& document);

    /// None for groups that libdxfrw writes well.
    [[nodiscard]] std::optional<std::string> group(std::string_view code) const;

private:
    std::vector<std::pair<int, double>> values_;
};

} // namespace pongocad::io::dxf
