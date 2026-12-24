#pragma once

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/Annotation.hpp>
#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Text.hpp>
#include <microcad/core/geometry/Vec2.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace microcad::core::geometry {

enum class DimensionArrow { ClosedFilled, Oblique };

/// How dimensions look. The defaults are AutoCAD's ISO-25, in millimetres on
/// paper; `scale` multiplies every size (100 for a drawing plotted 1:100).
struct DimensionStyle {
    std::string name{"ISO-25"};
    double textHeight{2.5};
    double arrowSize{2.5};
    double extensionOffset{0.625}; ///< gap between the object and its extension line
    double extensionBeyond{1.25};  ///< extension line past the dimension line
    double textGap{0.625};         ///< between the dimension line and the text
    double baselineSpacing{3.75};  ///< between the lines of baseline dimensions
    double scale{1.0};
    double lengthFactor{1.0}; ///< multiplies measured lengths, not angles
    int decimals{2};
    int angleDecimals{0};
    char decimalSeparator{','};
    bool trimZeros{true}; ///< "12,5" rather than "12,50"
    DimensionArrow arrow{DimensionArrow::ClosedFilled};
    TextStyle textStyle{}; ///< its fixed height, if any, replaces textHeight

    bool annotative{false}; ///< new objects are; `scale` then says nothing

    /// By what to multiply the sizes in an object with this style.
    [[nodiscard]] double shownScale(const Annotation& annotation) const noexcept;
    /// In the drawing. A fixed height is meant for it, so `scale` leaves it alone.
    [[nodiscard]] double shownTextHeight(const Annotation& annotation) const noexcept;

    /// Sizes are compared with the geometric tolerance.
    [[nodiscard]] bool operator==(const DimensionStyle& other) const noexcept;
};

enum class DimensionKind {
    Linear,
    Aligned,
    Radius,
    Diameter,
    Angular,
    ArcLength,
    Ordinate,    ///< one coordinate of a point
    JoggedRadius ///< of an arc whose centre is too far away to show
};

/// A filled arrow: the tip and two corners. `towards` leads into its body.
[[nodiscard]] std::array<Vec2, 3> arrowTriangle(const Vec2& tip, const Vec2& towards, double size) noexcept;

/// Everything there is to draw of a dimension.
struct DimensionParts {
    std::vector<LineSegment> lines;
    std::vector<Arc> arcs;
    std::vector<std::array<Vec2, 3>> arrows; ///< filled triangles, tip first
    Text text;
    /// The place on the dimension line the text sits above.
    Vec2 textAnchor;

    [[nodiscard]] BoundingBox boundingBox() const;
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const;
};

/// A dimension keeps the points it measures; its lines, arrows and text are
/// worked out from them and the style on every use.
struct Dimension {
    DimensionKind kind{DimensionKind::Linear};
    /// Linear, Aligned: the measured points. Radius: the centre and a point on
    /// the circle. Diameter: opposite points of the circle. Angular: a point
    /// on each arm. ArcLength: the ends of the arc. Ordinate: the point, only
    /// in `first`. JoggedRadius: as Radius.
    Vec2 first{};
    Vec2 second{};
    /// Angular: where the arms meet. ArcLength: the centre. Ordinate: where
    /// coordinates are counted from. JoggedRadius: shown in place of the centre.
    Vec2 vertex{};
    /// A point of the dimension line or arc. Radius, Diameter: where the text
    /// is. Angular, ArcLength: also tells which side of the arms is measured.
    /// Ordinate: the end of the leader.
    Vec2 linePoint{};
    /// Linear: direction of the dimension line. Ordinate: of the axis along
    /// which it measures.
    Angle rotation{};
    /// JoggedRadius: where the jog is, from the centre shown (0) to the circle (1).
    double jog{0.5};
    /// Empty: the measured value. "<>" stands for it inside other text.
    std::string text{};
    /// Linear, Aligned, Angular: text moved along the dimension line, from its
    /// middle towards `second`. nullopt: placed automatically.
    std::optional<double> textShift{};
    /// Of the text, in the drawing. nullopt: along the dimension line.
    std::optional<Angle> textAngle{};
    /// Linear, Aligned: of the extension lines from the dimension line, between
    /// 0 and half a turn. 0: they are perpendicular. Does not change the value.
    Angle slant{};
    /// Gaps in the lines, for what crosses them. One that is on none of the
    /// lines, e.g. after a move, leaves them whole.
    std::vector<LineSegment> breaks{};
    /// On a sheet, measuring the model through a view: model units in a unit of
    /// the sheet. Multiplies lengths on top of the style's factor.
    double viewFactor{1.0};
    /// A copy of the entry in the document's style table, which keeps it
    /// up to date.
    DimensionStyle style{};
    Annotation annotation{};
    /// The X axis it was drawn along: the text is to be read from below or
    /// from the left of it.
    Angle level{};

    /// The angle between two lines, in the sector where `at` lies.
    /// nullopt when they are parallel.
    [[nodiscard]] static std::optional<Dimension> betweenLines(
        const LineSegment& a,
        const LineSegment& b,
        const Vec2& at
    );

    /// Radius, Diameter, JoggedRadius.
    [[nodiscard]] bool isRadial() const noexcept;
    /// Angular, ArcLength: measures along an arc round the vertex.
    [[nodiscard]] bool isRound() const noexcept;
    /// Linear, Aligned.
    [[nodiscard]] bool isStraight() const noexcept;

    /// Length (times the factors) or angle in degrees.
    [[nodiscard]] double value() const noexcept;
    /// The value written out: "Ø12,5", "R4", "45°".
    [[nodiscard]] std::string measuredText() const;
    /// What is shown: measuredText() or the text typed instead of it.
    [[nodiscard]] std::string displayedText() const;

    [[nodiscard]] DimensionParts parts() const;

    /// The points measured, without the line position.
    [[nodiscard]] std::vector<Vec2> definitionPoints() const;
    /// Ends of the dimension line, where the arrows point.
    [[nodiscard]] std::array<Vec2, 2> lineEnds() const;

    /// Puts the dimension line through `point`; a radius or diameter turns. That
    /// of an arc length stays on the side of the arc.
    void placeLine(const Vec2& point) noexcept;
    /// Moves the text along the line to the place nearest `point`.
    void placeText(const Vec2& point);
    /// Moves the text to an end of the dimension line, as one who reads it sees
    /// them, or to its middle. Only where the text can be moved (textShift).
    void alignText(TextAlignH side);
    /// Extension lines in this direction. False when they cannot have it.
    bool slantTo(Angle direction) noexcept;
    /// Moves the jog to the place nearest `point`.
    void placeJog(const Vec2& point) noexcept;
    [[nodiscard]] Vec2 jogPoint() const noexcept;

    /// The definition points, then (Linear, Aligned) the line ends, then the text.
    [[nodiscard]] std::vector<Vec2> gripPoints() const;
    [[nodiscard]] Dimension withGripMoved(std::size_t grip, const Vec2& to) const;

    [[nodiscard]] BoundingBox boundingBox() const;
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const;
};

} // namespace microcad::core::geometry
