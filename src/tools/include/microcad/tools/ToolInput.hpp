#pragma once

#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/tools/Tool.hpp>

#include <string>
#include <string_view>
#include <variant>

namespace microcad::tools {

/// "x,y" in the UCS, "*x,y" in the world system
struct AbsolutePointInput {
    core::geometry::Vec2 point;
    bool world{false};
};
/// "@dx,dy", or "@*dx,dy" along the world axes
struct RelativePointInput {
    core::geometry::Vec2 delta;
    bool world{false};
};
/// "dist<angle" or "@dist<angle" (always relative to the last point)
struct PolarInput {
    double distance{0.0};
    double angleDegrees{0.0}; ///< counterclockwise from the X axis
    bool world{false};        ///< "@*dist<angle"
};
/// "12.5"; degrees counterclockwise when an angle was asked for
struct NumberInput {
    double value{0.0};
};
/// Anything else, e.g. "Z" to close a polyline.
struct KeywordInput {
    std::string keyword;
};
/// Looked like coordinates but did not parse ("10<abc").
struct InvalidInput {};

using ParsedInput = std::variant<
    AbsolutePointInput,
    RelativePointInput,
    PolarInput,
    NumberInput,
    KeywordInput,
    InvalidInput
>;

/// Parses trimmed, upper-cased command-line input.
[[nodiscard]] ParsedInput parseToolInput(
    std::string_view text, const core::model::DrawingUnits& units = {}, NumberKind kind = NumberKind::Length
);

/// Feeds typed input to the active tool. Returns false when the tool cannot
/// use it (the caller may then treat the text as a command name). Empty
/// input is not handled here: it means Enter, see Tool::finish().
bool applyTypedInput(
    Tool& tool,
    ToolHost& host,
    std::string_view text,
    const core::geometry::Vec2& cursorTarget
);

} // namespace microcad::tools
