#pragma once

// FILTER: objects chosen by any of their properties. A filter does not depend
// on the drawing it was made in: layers and styles are in it by their names.

#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/Ids.hpp>
#include <pongocad/tools/EntityProperties.hpp>

#include <span>
#include <string>
#include <variant>
#include <vector>

namespace pongocad::tools {

/// The key of the kind of an object; other keys are of PropertyRow.
inline constexpr const char* kObjectTypeKey = "type";

enum class FilterComparison { Equal, NotEqual, Greater, GreaterOrEqual, Less, LessOrEqual };

/// Numbers as in PropertyRow. Names and other values as text in English:
/// "ByLayer", "Yes", "255,0,0", "0.25 mm".
using FilterValue = std::variant<std::string, double>;

struct FilterCondition {
    std::string key{};
    std::string label{}; ///< to show it in a drawing without this property
    FilterComparison comparison{FilterComparison::Equal};
    FilterValue value{};

    [[nodiscard]] bool operator==(const FilterCondition&) const = default;
};

struct ObjectFilter {
    std::string name{};
    bool anyIsEnough{false}; ///< otherwise all conditions must be met
    std::vector<FilterCondition> conditions{};

    [[nodiscard]] bool operator==(const ObjectFilter&) const = default;
};

/// A property that objects of the drawing have, with the values it takes.
struct FilterProperty {
    PropertyRow row{}; ///< without a value
    std::vector<FilterValue> values{}; ///< different ones in order; not all when there are very many
};

/// Properties of the objects that can be selected in the current space; the
/// kind of the object is the first.
[[nodiscard]] std::vector<FilterProperty> filterProperties(const core::model::Document& document);

/// Whether the object meets the filter; false when it has no conditions. An
/// object without the property does not meet a condition, not even "≠".
/// Numbers that read the same are equal. In texts * and ? are wildcards, and
/// capitals do not matter. What is not filled in in the data is an empty text,
/// also in a field of numbers. Dates are texts such as 2026-12-30.
[[nodiscard]] bool matches(const core::model::Document& document, const core::model::Entity& entity, const ObjectFilter& filter);

/// Ids of the matching objects that can be selected, in draw order.
[[nodiscard]] std::vector<core::model::EntityId> filterObjects(const core::model::Document& document, const ObjectFilter& filter);

/// The kind, layer and colour of the objects, as far as they agree in them.
[[nodiscard]] std::vector<FilterCondition> conditionsLike(
    const core::model::Document& document, std::span<const core::model::EntityId> objects
);

} // namespace pongocad::tools
