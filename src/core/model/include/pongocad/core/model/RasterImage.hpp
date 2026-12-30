#pragma once

#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Insert.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace pongocad::core::model {

/// A picture or a page of a PDF from a file (IMAGEATTACH, PDFATTACH), only pointed at: the file is not a part
/// of the drawing. Places in it are measured by its sides: 0,0 is the lower
/// left corner and 1,1 the upper right one.
struct RasterImage {
    static constexpr int kMostFade = 100;
    static constexpr int kNormal = 50; ///< brightness and contrast as in the file

    /// Pages have no pixels of their own: they are drawn as sharply as needed, up to this.
    static constexpr double kPagePixelsPerInch = 1200.0;

    std::string file{};   ///< the whole path, UTF-8, with "/"
    int page{0};          ///< of a PDF, from 1; 0 for a picture
    int pixelsWide{1};    ///< when it was attached or last read
    int pixelsHigh{1};
    geometry::Vec2 position{};     ///< the lower left corner
    geometry::Vec2 u{1.0, 0.0};    ///< the whole bottom side
    geometry::Vec2 v{0.0, 1.0};    ///< the whole left side, upwards
    int brightness{kNormal};       ///< 0-100
    int contrast{kNormal};         ///< 0-100
    int fade{0};                   ///< 0-100: how far it goes to the background
    bool transparent{true};        ///< what lies below shows through see-through parts of the file
    InsertClip clip{};             ///< in places of the picture, so that it follows it

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] static int pagePixels(double inches) noexcept;
    [[nodiscard]] bool isClipped() const noexcept { return clip.on && clip.isSet(); }
    [[nodiscard]] double width() const noexcept { return u.length(); }
    [[nodiscard]] double height() const noexcept { return v.length(); }
    [[nodiscard]] geometry::Angle rotation() const noexcept { return u.angle().normalizedTwoPi(); }
    /// The name of the file without its folder.
    [[nodiscard]] std::string fileName() const;

    [[nodiscard]] geometry::Vec2 toDrawing(const geometry::Vec2& inImage) const noexcept { return position + u * inImage.x + v * inImage.y; }
    [[nodiscard]] geometry::Vec2 toImage(const geometry::Vec2& inDrawing) const noexcept;

    /// The outline of the clip in the drawing, also when it is off.
    [[nodiscard]] std::vector<geometry::Vec2> clipOutline() const;
    /// The corners of what is seen: those of the clip or of the whole picture.
    [[nodiscard]] std::vector<geometry::Vec2> outline() const;
    [[nodiscard]] geometry::Polyline frame() const;

    /// `move` has to keep straight lines straight and parallel ones parallel.
    template <typename Move>
    [[nodiscard]] RasterImage withPointsMoved(Move move) const {
        auto out = *this;
        out.position = move(position);
        out.u = move(position + u) - out.position;
        out.v = move(position + v) - out.position;
        return out;
    }

    /// The corners of the frame. One of a whole picture changes its size, one
    /// of a clip only what is seen.
    [[nodiscard]] std::vector<geometry::Vec2> gripPoints() const { return outline(); }
    [[nodiscard]] RasterImage withGripMoved(std::size_t index, const geometry::Vec2& to) const;

    [[nodiscard]] geometry::BoundingBox boundingBox() const noexcept;
    /// Of the frame: only that is picked, or a picture under the drawing would
    /// take every click.
    [[nodiscard]] geometry::Vec2 closestPoint(const geometry::Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const geometry::Vec2& point) const noexcept;
};

} // namespace pongocad::core::model
