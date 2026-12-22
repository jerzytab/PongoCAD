#pragma once

#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Ids.hpp>

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::core::model {

/// A sheet ready to print. Its objects are entities of its space, in
/// millimetres of paper from the lower left corner.
struct Layout {
    SpaceId id{};
    std::string name;
    double width{297.0};
    double height{210.0};
    double margin{10.0};    ///< drawn dashed; new sheet views stay inside it
    bool monochrome{false}; ///< print everything in black

    [[nodiscard]] geometry::BoundingBox sheet() const noexcept;
    /// The sheet without its margins.
    [[nodiscard]] geometry::BoundingBox printable() const noexcept;

    [[nodiscard]] bool operator==(const Layout&) const noexcept = default;
};

/// A window in a sheet that shows a part of the model at a scale (RZUTNIA).
/// Always upright: turning one only moves it.
struct SheetView {
    geometry::Vec2 center{};      ///< on the sheet
    double width{100.0};          ///< on the sheet
    double height{100.0};
    geometry::Vec2 viewCenter{};  ///< the model point in the middle
    double scale{1.0};            ///< millimetres of paper per model unit
    std::vector<LayerId> frozenLayers{}; ///< not shown here, though in the model; sorted

    [[nodiscard]] geometry::Vec2 toModel(const geometry::Vec2& sheet) const noexcept;
    [[nodiscard]] geometry::Vec2 toSheet(const geometry::Vec2& model) const noexcept;
    /// The part of the model it shows.
    [[nodiscard]] geometry::BoundingBox modelBox() const noexcept;
    [[nodiscard]] geometry::Polyline outline() const;
    /// Centre, then the corners from the lower left one, counter-clockwise.
    [[nodiscard]] std::array<geometry::Vec2, 5> gripPoints() const noexcept;
    /// A corner moves the frame, not the model behind it.
    [[nodiscard]] SheetView withGripMoved(std::size_t index, const geometry::Vec2& position) const;
    /// The other centre and scale so that `box` fits, at a standard scale if possible.
    [[nodiscard]] SheetView showing(const geometry::BoundingBox& box) const;

    /// Picked by its frame, not by what it shows.
    [[nodiscard]] geometry::BoundingBox boundingBox() const noexcept;
    [[nodiscard]] geometry::Vec2 closestPoint(const geometry::Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const geometry::Vec2& point) const noexcept;
};

struct PaperSize {
    std::string_view name;
    double width; ///< the shorter side
    double height;
};

[[nodiscard]] std::span<const PaperSize> paperSizes() noexcept;

/// From the largest (10:1) to the smallest (1:5000).
[[nodiscard]] std::span<const double> standardScales() noexcept;
/// "1:50", "2:1"
[[nodiscard]] std::string scaleText(double scale);
/// Reads "1:50", "2:1" or a plain factor; nullopt unless positive.
[[nodiscard]] std::optional<double> parseScale(std::string_view text);

} // namespace microcad::core::model
