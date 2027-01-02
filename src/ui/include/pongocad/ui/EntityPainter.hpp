#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/Theme.hpp>
#include <pongocad/ui/GlyphPainter.hpp>
#include <pongocad/ui/Viewport.hpp>

#include <QColor>
#include <QPainterPath>
#include <QPen>

#include <optional>
#include <span>
#include <vector>

class QPainter;

namespace pongocad::io::geo {
class PlacedMap;
}

namespace pongocad::ui {

struct ServicePicture;

struct DrawStyle {
    bool lineweights{true};
    /// Lineweights in true size on a sheet; 0: a few pixels whatever the zoom,
    /// as AutoCAD shows the model.
    double pixelsPerMm{0.0};
    double thinnestPen{1.0}; ///< pixels
    double pointArm{4.0};    ///< half the cross of a point, pixels
    bool onPaper{false};     ///< white lines are black
    bool monochrome{false};  ///< everything is black
    bool viewFrames{true};   ///< frames of sheet views
    bool printing{false};    ///< without the layers that are not printed
    bool waiting{false};     ///< for maps from the internet, which otherwise come later
    QColor background{CadPalette::kCanvasBg}; ///< of the model; white lines are black on a light one
    double lockedFade{0.0};  ///< how far objects on locked layers go to the background, 0-1
};

/// `arm`: half the size of the mark, in pixels.
void drawPointMark(QPainter& painter, const QPointF& at, double arm, const core::model::PointStyle& style);

/// Draws objects of a document, on the screen or on paper.
class EntityPainter {
public:
    /// The references must outlive the painter.
    EntityPainter(
        const core::model::Document& document, const Viewport& view, GlyphPainter& glyphs, const DrawStyle& style = {}
    );

    /// Only these layers, even if turned off or frozen. They must outlive the painter.
    void showOnly(std::span<const core::model::LayerId> layers) noexcept { only_ = layers; }
    /// Only what lies in this part of the world, instead of all that is seen.
    void showOnlyIn(const core::geometry::BoundingBox& part) noexcept { visible_ = part; }
    /// Colour, linetype and lineweight as set; blocks part by part.
    void draw(QPainter& painter, const core::model::Entity& entity) const;
    /// In its own linetype, but with another pen.
    void draw(QPainter& painter, const core::model::Entity& entity, const QPen& pen) const;
    /// Only the shape, with the pen as it is; the frame of a sheet view.
    void drawShape(QPainter& painter, const core::model::EntityGeometry& geometry, const QPen& pen) const;
    /// Only the pictures: that object or what lies in its block.
    void drawPictures(QPainter& painter, const core::model::Entity& entity) const;
    [[nodiscard]] static bool hasPictures(const core::model::EntityGeometry& geometry);
    /// Calls draw(part) for what is seen of a block, with the painter clipped as the block is.
    template <typename Draw>
    void drawParts(QPainter& painter, const core::model::Entity& insert, Draw draw) const;
    /// What a sheet view shows of the model.
    void drawModelIn(QPainter& painter, const core::model::SheetView& view) const;
    /// Maps under the model. What is not read yet is asked for, and comes later.
    void drawMaps(QPainter& painter) const;
    /// Whose the shown maps from the internet are, as their servers want it told.
    void drawMapCredits(QPainter& painter, const QRectF& place) const;
    /// Every visible object of a space.
    void drawSpace(QPainter& painter, core::model::SpaceId space) const;

    /// Objects on the screen: sheet views, then hatches, then the rest.
    [[nodiscard]] std::vector<const core::model::Entity*> inDrawOrder(core::model::SpaceId space) const;
    [[nodiscard]] bool isLayerShown(const core::model::Entity& entity) const noexcept;
    /// Half the size of a point, in pixels.
    [[nodiscard]] double pointArm() const noexcept;
    /// A colour as the paper and a locked layer change it.
    [[nodiscard]] QColor shownColor(const core::geometry::Rgb& rgb, bool faded) const;

private:
    [[nodiscard]] QPen entityPen(const core::model::Entity& entity) const;
    [[nodiscard]] bool areFramesShown(core::model::FrameMode mode) const noexcept;
    [[nodiscard]] QPainterPath pathOf(std::span<const core::geometry::Vec2> corners) const;
    [[nodiscard]] bool isFaded(const core::model::Entity& entity) const noexcept;
    /// Where to look for objects.
    [[nodiscard]] core::geometry::BoundingBox area() const;
    void drawPoint(QPainter& painter, const core::geometry::Point& point) const;
    /// How far drawn chords may be from a curve, in world units.
    [[nodiscard]] double chordError() const noexcept;
    /// A pixel of the screen in the drawing. Nothing smaller needs all its details; 0 on paper, where all are kept.
    [[nodiscard]] double speck(const QPainter& painter) const;
    /// Dashes and marks along a path of world points, only where it is visible.
    void drawPatternPath(
        QPainter& painter, std::span<const core::geometry::Vec2> points, const core::geometry::LinePattern& pattern, double scale
    ) const;
    void drawMarks(
        QPainter& painter, std::span<const core::geometry::Vec2> points, const core::geometry::LinePattern& pattern, double scale
    ) const;
    /// Filled with the colour of the pen; where thinner than the pen, a line.
    void drawWide(QPainter& painter, const core::geometry::Polyline& line, const QPen& pen) const;
    void drawWideDashes(
        QPainter& painter, const core::geometry::Polyline& line, const core::geometry::LinePattern& pattern, double scale, const QPen& pen
    ) const;
    void drawArc(QPainter& painter, const core::geometry::Arc& arc) const;
    void drawHatch(QPainter& painter, const core::geometry::Hatch& hatch, const QPen& pen) const;
    void drawMultilineFill(QPainter& painter, const core::model::Entity& entity, const core::model::Multiline& line) const;
    void drawFeatures(QPainter& painter, const io::geo::PlacedMap& map) const;
    [[nodiscard]] std::shared_ptr<const io::geo::PlacedMap> objectsOf(const core::model::MapLayer& layer) const;
    void drawService(QPainter& painter, const core::model::MapLayer& layer) const;
    void drawServicePicture(QPainter& painter, const core::model::MapLayer& layer, const ServicePicture& picture, bool isPhoto) const;
    enum class Ground { Plain, Map, Photo }; ///< Photo: a map that keeps its colours on a dark background
    [[nodiscard]] Ground groundOfModel() const;
    void drawPicture(QPainter& painter, const core::model::RasterImage& image) const;
    /// The name of the file, in place of a picture that is not there.
    void drawMissing(QPainter& painter, const core::model::RasterImage& image, const QPen& pen) const;
    void drawEllipse(QPainter& painter, const core::geometry::Ellipse& ellipse) const;
    void drawText(QPainter& painter, const core::geometry::Text& text) const;
    /// So that one sees which letters write themselves. Not printed.
    void drawFieldGround(QPainter& painter, const core::geometry::Text& text) const;
    [[nodiscard]] QPointF worldToScreen(const core::geometry::Vec2& world) const noexcept;

    const core::model::Document& document_;
    const Viewport& view_;
    GlyphPainter& glyphs_;
    DrawStyle style_;
    core::geometry::BoundingBox visible_; ///< the part of the world worth drawing
    core::geometry::BoundingBox whole_;   ///< all that is seen, also when only a part is drawn anew
    std::span<const core::model::LayerId> frozenHere_{}; ///< in the sheet view being drawn
    std::span<const core::model::LayerLook> looksHere_{};
    std::optional<double> scaleHere_{}; ///< for which annotative objects are drawn there
    std::optional<std::span<const core::model::LayerId>> only_{};
    mutable core::model::CoarseBlocks coarse_{}; ///< kept for one picture only
};

} // namespace pongocad::ui
