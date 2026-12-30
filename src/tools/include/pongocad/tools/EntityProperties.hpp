#pragma once

// What the PROPERTIES palette shows for a selection, and how an edit in it
// becomes an undoable command. No Qt: the palette only draws these rows.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/Ids.hpp>

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace pongocad::tools {

enum class PropertyKind {
    Text,   ///< read-only text (object type, count)
    Content, ///< editable text; "\P" stands for a line break
    Number, ///< a length, or a coordinate in the current UCS
    Factor, ///< a ratio or an area
    Count,  ///< a whole number
    Angle,  ///< a direction; degrees counterclockwise from the X axis of the world
    Turn,   ///< a rotation; degrees counterclockwise, in the world
    Span,   ///< any other angle; degrees
    Layer,
    Color,
    Linetype,
    Lineweight,
    TextStyle,      ///< name of a text style
    DimensionStyle, ///< name of a dimension style
    LeaderStyle,    ///< name of a leader style
    MultilineStyle, ///< name of a multiline style
    Scale,          ///< text such as "1:75"; one of the drawing's may be chosen
    TableStyle,     ///< name of a table style
    HatchPattern,   ///< name of a hatch pattern
    GradientShape,  ///< name of the shape of a gradient
    CustomColor,    ///< any colour, but neither ByLayer nor ByBlock
    Flag,
    Choice, ///< one of `options`; empty when it is none of them
    Date,   ///< text such as 2026-12-30, or empty
    Pick,   ///< does something with one of `options`; never has a value
};

/// One value in a row; std::nullopt in a row's value means the selected
/// objects differ (*VARIES*).
using PropertyValue = std::variant<
    std::string, double, core::model::LayerId, core::model::ColorRgb, bool, core::model::LinetypeId, core::model::Lineweight
>;

struct PropertyRow {
    std::string key;   ///< stable id, e.g. "layer", "start.x", "radius"
    std::string group; ///< "General" or "Geometry"
    std::string label;
    PropertyKind kind{PropertyKind::Text};
    std::optional<PropertyValue> value;
    bool readOnly{false};
    std::vector<std::string> options{}; ///< of a Choice
};

struct PropertySheet {
    /// "Line", "Circle", ... or "Wszystkie (3)" for mixed types; "No selection".
    std::string title;
    std::vector<PropertyRow> rows;
};

/// Names shown for the values of geometry::GradientShape, in their order.
[[nodiscard]] std::span<const std::string_view> gradientShapeNames() noexcept;

/// Texts.
[[nodiscard]] bool takesTextStyle(const core::model::EntityGeometry& geometry) noexcept;
/// Dimensions and leaders.
[[nodiscard]] bool takesDimensionStyle(const core::model::EntityGeometry& geometry) noexcept;
[[nodiscard]] bool takesLeaderStyle(const core::model::EntityGeometry& geometry) noexcept;
[[nodiscard]] bool takesTableStyle(const core::model::EntityGeometry& geometry) noexcept;

/// Whether a line could follow others is looked up in the whole drawing;
/// without `mayFollow` only a line that does follow them says so.
[[nodiscard]] PropertySheet describeSelection(
    const core::model::Document& document,
    std::span<const core::model::EntityId> selection,
    bool mayFollow = true
);

/// The few rows that are changed most often, for QUICKPROPERTIES.
[[nodiscard]] PropertySheet mostUsed(PropertySheet sheet);

inline constexpr std::string_view kAddDataSetKey = "data_add";
inline constexpr std::string_view kRemoveDataSetKey = "data_remove";

/// What the user tells about the objects: the group and the label are names given by the user.
[[nodiscard]] bool isDataRow(const PropertyRow& row) noexcept;

/// Rows with which the objects are given sets of data and lose them. Their options are names given by the user.
[[nodiscard]] std::vector<PropertyRow> dataSetRows(const core::model::Document& document, std::span<const core::model::EntityId> selection);

/// The value of a row as text in the units of the drawing, for LIST.
[[nodiscard]] std::string valueText(const core::model::Document& document, const PropertyRow& row);

/// The opposite for a number, typed with a point or a comma. `ucs`: degrees the
/// UCS is turned by.
[[nodiscard]] std::optional<double> parseNumber(
    const core::model::DrawingUnits& units, double ucs, PropertyKind kind, std::string text
);

/// The command that sets `key` to `value` on every selected object, or
/// nullptr if the key is unknown, read-only, the value invalid (e.g. a
/// negative radius) or nothing would change.
[[nodiscard]] std::unique_ptr<core::commands::Command> makePropertyChange(
    const core::model::Document& document,
    std::span<const core::model::EntityId> selection,
    std::string_view key,
    const PropertyValue& value
);

/// Polish name of the object type, as the palette and QSELECT show it.
[[nodiscard]] std::string_view entityTypeName(const core::model::EntityGeometry& geometry) noexcept;

} // namespace pongocad::tools
