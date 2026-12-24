#pragma once

#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Color.hpp>
#include <microcad/core/model/LineStyle.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace microcad::core::model {

/// One of the parallel lines.
struct MultilineElement {
    double offset{0.0}; ///< to the left of the way it was drawn, times the scale
    ColorRgb color{ColorRgb::fromByLayer()}; ///< "ByLayer": that of the object
    LinetypeId linetype{};                   ///< "ByLayer": that of the object

    [[nodiscard]] bool operator==(const MultilineElement&) const noexcept = default;
};

struct MultilineCap {
    static constexpr double kLeastAngle = 10.0;
    static constexpr double kMostAngle = 170.0;

    bool line{false};
    bool outerArc{false};  ///< between the outermost elements
    bool innerArcs{false}; ///< between the pairs of the others
    double angle{90.0};    ///< degrees between the multiline and its end

    [[nodiscard]] bool operator==(const MultilineCap&) const noexcept = default;
};

struct MultilineStyle {
    static constexpr std::size_t kMostElements = 16; ///< as in AutoCAD

    std::string name{"Standard"};
    std::string description{};
    std::vector<MultilineElement> elements{MultilineElement{0.5}, MultilineElement{-0.5}};
    MultilineCap start{};
    MultilineCap end{};
    std::optional<ColorRgb> fill{};
    bool joints{false}; ///< lines across it at the vertices

    [[nodiscard]] bool operator==(const MultilineStyle&) const noexcept = default;
};

/// Which of the elements runs through the points.
enum class MultilineAlign { Top, Zero, Bottom };

/// A part of one element that is not drawn. The distances are measured along
/// the element from where it starts in the segment, so that moving a vertex
/// leaves the gap where it was.
struct MultilineCut {
    std::size_t segment{0};
    std::size_t element{0};
    double from{0.0};
    std::optional<double> to{}; ///< nothing: up to the end of the segment
};

struct MultilinePiece {
    std::variant<geometry::LineSegment, geometry::Arc> shape;
    std::size_t element{0}; ///< whose looks it has
};

struct MultilinePieces {
    std::vector<MultilinePiece> lines{};
    std::vector<geometry::Polyline> fill{}; ///< closed outlines
};

/// Parallel lines drawn as one object (MLINE).
struct Multiline {
    std::vector<geometry::Vec2> points{};
    bool closed{false};
    double scale{1.0}; ///< a negative one swaps the sides
    MultilineAlign align{MultilineAlign::Top};
    MultilineStyle style{}; ///< a copy, like that of a dimension
    std::vector<MultilineCut> cuts{};
    bool startCap{true}; ///< false where it was joined to another one
    bool endCap{true};

    /// A straight part of the line through the points.
    struct Segment {
        geometry::Vec2 origin{};
        geometry::Vec2 direction{1.0, 0.0};
        double length{0.0};
        double startSlant{0.0}; ///< how far along an element one unit to the left starts
        double endSlant{0.0};

        [[nodiscard]] geometry::Vec2 normal() const noexcept { return direction.perpCcw(); }
        [[nodiscard]] double along(const geometry::Vec2& p) const noexcept { return (p - origin).dot(direction); }
        [[nodiscard]] geometry::Vec2 at(double along, double across) const noexcept {
            return origin + direction * along + normal() * across;
        }
    };

    [[nodiscard]] bool isValid() const noexcept { return points.size() >= 2 && !style.elements.empty(); }
    [[nodiscard]] std::size_t segmentCount() const noexcept;
    [[nodiscard]] std::vector<Segment> segments() const;
    /// Signed distance of the element to the left of the points.
    [[nodiscard]] double offsetOf(std::size_t element) const noexcept;
    /// The elements from the one farthest to the left.
    [[nodiscard]] std::vector<std::size_t> fromLeft() const;
    [[nodiscard]] double width() const;

    /// The parts of an element drawn in a segment, as distances along the
    /// segment from its origin.
    [[nodiscard]] std::vector<std::pair<double, double>> drawnParts(const Segment& segment, std::size_t index, std::size_t element) const;
    [[nodiscard]] MultilinePieces pieces() const;

    /// `move` has to keep the sizes.
    template <typename Move>
    [[nodiscard]] Multiline withPointsMoved(Move move) const {
        auto out = *this;
        for (auto& point : out.points) {
            point = move(point);
        }
        return out;
    }
    /// `move` makes everything `factor` times larger.
    template <typename Move>
    [[nodiscard]] Multiline scaled(Move move, double factor) const {
        auto out = withPointsMoved(move);
        out.scale *= factor;
        for (auto& cut : out.cuts) {
            cut.from *= factor;
            if (cut.to) {
                *cut.to *= factor;
            }
        }
        return out;
    }

    [[nodiscard]] std::vector<geometry::Vec2> gripPoints() const { return points; }
    [[nodiscard]] Multiline withGripMoved(std::size_t grip, const geometry::Vec2& to) const;

    [[nodiscard]] geometry::BoundingBox boundingBox() const;
    [[nodiscard]] geometry::Vec2 closestPoint(const geometry::Vec2& point) const;
    [[nodiscard]] double distanceToPoint(const geometry::Vec2& point) const;
};

} // namespace microcad::core::model
