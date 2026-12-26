#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Color.hpp>
#include <pongocad/core/model/Ids.hpp>
#include <pongocad/core/model/LineStyle.hpp>

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::model {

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

/// How a layer looks in one sheet view, where it differs from the layer itself.
struct LayerLook {
    LayerId layer{};
    std::optional<ColorRgb> color{};
    std::optional<LinetypeId> linetype{};
    std::optional<Lineweight> lineweight{};

    [[nodiscard]] bool isSet() const noexcept { return color || linetype || lineweight; }
    [[nodiscard]] bool operator==(const LayerLook&) const noexcept = default;
};

/// The one of the layer among those sorted by layers; nullptr if there is none.
[[nodiscard]] const LayerLook* findLook(std::span<const LayerLook> looks, LayerId layer) noexcept;

/// A window in a sheet that shows a part of the model at a scale (MVIEW).
/// Always upright: turning one only moves it.
struct SheetView {
    geometry::Vec2 center{};      ///< on the sheet
    double width{100.0};          ///< on the sheet
    double height{100.0};
    geometry::Vec2 viewCenter{};  ///< the model point in the middle
    double scale{1.0};            ///< millimetres of paper per model unit
    std::vector<LayerId> frozenLayers{}; ///< not shown here, though in the model; sorted
    std::vector<LayerLook> looks{};      ///< sorted by layers, all of them set
    /// Corners of a frame that is not a rectangle (VPCLIP), measured from
    /// `center`; empty: a rectangle. They reach exactly to the width and height.
    std::vector<geometry::Vec2> clip{};

    /// Puts it in place of the one of that layer; one that sets nothing only takes that away.
    void setLook(LayerLook look);

    [[nodiscard]] geometry::Vec2 toModel(const geometry::Vec2& sheet) const noexcept;
    [[nodiscard]] geometry::Vec2 toSheet(const geometry::Vec2& model) const noexcept;
    /// The part of the model it shows.
    [[nodiscard]] geometry::BoundingBox modelBox() const noexcept;
    [[nodiscard]] bool isClipped() const noexcept { return !clip.empty(); }
    /// Its corners on the sheet, those of a rectangle from the lower left one,
    /// counter-clockwise.
    [[nodiscard]] std::vector<geometry::Vec2> corners() const;
    [[nodiscard]] geometry::Polyline outline() const;
    /// Whether the model is seen at that point of the sheet.
    [[nodiscard]] bool contains(const geometry::Vec2& sheet) const;
    /// With another frame, given on the sheet; the model stays in place.
    [[nodiscard]] SheetView clippedTo(const std::vector<geometry::Vec2>& corners) const;
    /// With a frame of the same shape.
    void resize(double newWidth, double newHeight);
    /// `turn` gets directions from the centre. For a rectangle nothing changes.
    template <typename Turn>
    void turnFrame(Turn turn);
    /// Centre, then the corners.
    [[nodiscard]] std::vector<geometry::Vec2> gripPoints() const;
    /// A corner moves the frame, not the model behind it.
    [[nodiscard]] SheetView withGripMoved(std::size_t index, const geometry::Vec2& position) const;
    /// The other centre and scale so that `box` fits, at a standard scale if possible.
    [[nodiscard]] SheetView showing(const geometry::BoundingBox& box) const;

    /// Picked by its frame, not by what it shows.
    [[nodiscard]] geometry::BoundingBox boundingBox() const noexcept;
    [[nodiscard]] geometry::Vec2 closestPoint(const geometry::Vec2& point) const;
    [[nodiscard]] double distanceToPoint(const geometry::Vec2& point) const;
};

template <typename Turn>
void SheetView::turnFrame(Turn turn) {
    if (!isClipped()) {
        return;
    }
    std::vector<geometry::Vec2> turned;
    for (const auto& p : clip) {
        turned.push_back(center + turn(p));
    }
    *this = clippedTo(turned);
}

enum class ViewArrangement {
    Columns,
    Rows,
    LargeLeft, ///< and the others one above another beside it
    LargeRight,
    LargeTop,
    LargeBottom,
    Grid
};

/// Frames of `count` viewports with a small space between them, in place of one.
[[nodiscard]] std::vector<geometry::BoundingBox> dividedFrame(
    const geometry::BoundingBox& frame, std::size_t count, ViewArrangement arrangement
);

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

} // namespace pongocad::core::model
