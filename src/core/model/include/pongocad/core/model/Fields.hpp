#pragma once

// Fields: parts of texts, or cells of tables, that say something about the drawing and are written
// anew when it changes. A field is a run of the text (geometry::TextField) or a whole cell, so
// the letters shown are always ordinary letters of its content.

#include <pongocad/core/model/Document.hpp>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::model {

struct FieldTime {
    int year{2000};
    int month{1};
    int day{1};
    int hour{0};
    int minute{0};
};

/// What a drawing does not know about itself.
struct FieldFacts {
    std::string file{}; ///< with the folder, "/" between them; empty: not saved yet
    FieldTime now{};
    bool saving{false}; ///< only then the date of saving changes
};

/// Shown when there is nothing to tell.
inline constexpr std::string_view kEmptyField = "----";
/// Shown when the object is gone, or has no such value.
inline constexpr std::string_view kLostField = "####";

/// "dd.MM.yyyy HH:mm": yyyy, yy, MM, M, dd, d, HH, H and mm become numbers,
/// anything else stays.
[[nodiscard]] std::string formatTime(const FieldTime& time, std::string_view format);

/// The letters of a field in a text of the space; none when it should stay as
/// it is, for want of facts.
[[nodiscard]] std::optional<std::string> fieldValue(
    const Document& document, SpaceId space, const geometry::TextField& field, const FieldFacts* facts
);
/// The same for a cell, with the decimal separator of the table.
[[nodiscard]] std::optional<std::string> cellFieldValue(
    const Document& document, SpaceId space, const geometry::Table& table, const geometry::TextField& field, const FieldFacts* facts
);
/// Whether the shape of the object has the value; for choosing it. Never for Data.
[[nodiscard]] bool hasFieldValue(const EntityGeometry& geometry, geometry::TextObjectValue value);

/// Texts and tables whose fields have other values now, with the new ones. Without
/// facts only the fields that tell about the drawing itself are looked at.
[[nodiscard]] std::vector<Entity> textsWithNewFields(const Document& document, const FieldFacts* facts = nullptr);

[[nodiscard]] bool hasFields(const EntityGeometry& geometry) noexcept;
/// Whether some field tells what is in the own data of an object.
[[nodiscard]] bool hasDataFields(const EntityGeometry& geometry);
/// Calls `change` for every field; the letters stay.
void changeEachField(EntityGeometry& geometry, const std::function<void(geometry::TextField&)>& change);
/// The letters stay.
void dropFields(EntityGeometry& geometry);
/// Gives fields of objects other objects to tell about; a field that gets none
/// becomes letters.
void redirectFields(EntityGeometry& geometry, const std::function<std::optional<EntityId>(EntityId)>& other);

} // namespace pongocad::core::model
