#pragma once

#include <opencad2d/core/geometry/Vec2.hpp>
#include <opencad2d/tools/Tool.hpp>

#include <string>
#include <string_view>
#include <variant>

namespace opencad2d::tools {

/// "x,y"
struct AbsolutePointInput {
    core::geometry::Vec2 point;
};
/// "@dx,dy"
struct RelativePointInput {
    core::geometry::Vec2 delta;
};
/// "dist<angle" or "@dist<angle" (always relative to the last point)
struct PolarInput {
    double distance{0.0};
    double angleDegrees{0.0};
};
/// "12.5"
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
[[nodiscard]] ParsedInput parseToolInput(std::string_view text);

/// Feeds typed input to the active tool. Returns false when the tool cannot
/// use it (the caller may then treat the text as a command name). Empty
/// input is not handled here: it means Enter, see Tool::finish().
bool applyTypedInput(
    Tool& tool,
    ToolHost& host,
    std::string_view text,
    const core::geometry::Vec2& cursorTarget
);

} // namespace opencad2d::tools
