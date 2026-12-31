#pragma once

#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/snap/PageLines.hpp>

#include <optional>
#include <string_view>
#include <utility>

namespace pongocad::core::snap {

enum class SnapType {
    None,
    Endpoint,
    Midpoint,
    Center,
    GeomCenter,
    Node,
    Insertion,
    Quadrant,
    Intersection,
    Perpendicular,
    Tangent,
    Nearest,
    Grid
};

struct SnapSettings {
    bool osnapEnabled{true};
    bool gridSnapEnabled{false};

    bool endpoint{true};
    bool midpoint{true};
    bool center{true};
    bool geomCenter{false};
    bool quadrant{false};
    bool intersection{true};
    bool perpendicular{false};
    bool tangent{false};
    bool nearest{false};
    bool node{true};       ///< POINT objects
    bool insertion{false}; ///< insertion point of text

    // Extension is found by core/snap/Tracking (from acquired points).
    bool extension{true};
    // So are these two, from lines and arcs the cursor has rested on.
    bool apparentIntersection{false};
    bool parallel{false};

    bool pageLines{true}; ///< also to the lines of PDF pages and maps under the drawing

    bool operator==(const SnapSettings&) const = default;
};

struct SnapResult {
    SnapType type{SnapType::None};
    geometry::Vec2 point{};
    double distance{0.0};

    [[nodiscard]] constexpr bool isValid() const noexcept {
        return type != SnapType::None;
    }
};

[[nodiscard]] std::string_view snapTypePolishName(SnapType type) noexcept;

/// Points and lines of maps within `reach` of a point of the model.
using MapLinesFinder = std::function<std::vector<model::EntityGeometry>(const geometry::Vec2& at, double reach)>;

class SnapEngine {
public:
    SnapEngine() = default;

    [[nodiscard]] bool isEnabled() const noexcept;
    void setEnabled(bool enabled) noexcept;

    [[nodiscard]] const SnapSettings& settings() const noexcept;
    void setSettings(const SnapSettings& newSettings) noexcept;
    /// Without one the lines of PDF pages are not found.
    void setPageLines(PageLinesFinder finder) { pageLines_ = std::move(finder); }

    /// The same for files of maps under the model.
    void setMapLines(MapLinesFinder finder) { mapLines_ = std::move(finder); }

    [[nodiscard]] SnapResult findBestSnap(
        const model::Document& document,
        const geometry::Vec2& cursorWorld,
        double apertureRadiusWorld,
        std::optional<geometry::Vec2> referencePoint = std::nullopt,
        double gridStepWorld = 10.0
    ) const;

private:
    SnapSettings settings_{};
    PageLinesFinder pageLines_{};
    MapLinesFinder mapLines_{};
};

} // namespace pongocad::core::snap
