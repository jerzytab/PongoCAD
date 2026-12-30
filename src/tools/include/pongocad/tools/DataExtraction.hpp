#pragma once

// DATAEXTRACTION: lists what a drawing is made of, as a table in it or a file for a spreadsheet.

#include <pongocad/core/geometry/Table.hpp>
#include <pongocad/core/model/Document.hpp>

#include <cstddef>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace pongocad::tools {

struct DataOptions {
    enum class Kind {
        Blocks,    ///< how many of each
        Quantities, ///< lengths and areas by layers
        Data        ///< what is told about each object that has the `set`
    };
    Kind kind{Kind::Blocks};
    bool layers{false};    ///< blocks of each layer separately
    bool values{true};     ///< blocks with other attributes, lengths or angles separately
    bool objects{true};    ///< lines, circles... of a layer separately
    bool total{true};      ///< the last row adds up the others
    bool measures{false};  ///< the length and the area of each object of Data
    std::string set{};     ///< of Data
    double unit{1.0};      ///< lengths are multiplied by it, areas by its square
};

struct DataColumn {
    enum class Role { Block, Layer, Value, Number, Flag, Object, Count, Length, Area };
    Role role{Role::Block};
    std::string name{}; ///< of a Value, Number or Flag: the tag of an attribute, the name of a parameter or of a field of data

    [[nodiscard]] bool operator==(const DataColumn&) const = default;
};

/// An object has no such value; a text; or a number, angles in degrees.
using DataCell = std::variant<std::monostate, std::string, double>;

/// Objects are named as by entityTypeName(). Cells of a Flag are "Yes" or "No".
struct DataSheet {
    std::vector<DataColumn> columns;
    std::vector<std::vector<DataCell>> rows; ///< sorted
    bool total{false}; ///< the last row is one, with nothing in the columns that do not add up
};

/// Blocks and objects inside other blocks do not count.
[[nodiscard]] DataSheet extractData(
    const core::model::Document& document, std::span<const core::model::Entity* const> entities, const DataOptions& options
);

/// The sheet in letters, with `names` above it.
struct DataTexts {
    std::vector<std::string> names;
    std::vector<std::vector<std::string>> rows;
};

/// A text that would be a formula begins with a space.
[[nodiscard]] core::geometry::Table dataTable(const DataTexts& texts, std::string title, const core::geometry::TableStyle& style, double scale);

/// UTF-8 with a mark that tells so. Fields are divided by a semicolon when `decimalSeparator` is a
/// comma. A spreadsheet runs what looks like a formula, so such a text begins with an apostrophe.
[[nodiscard]] std::string dataCsv(const DataTexts& texts, char decimalSeparator);

/// `decimals`: at most; zeros at the end are left out.
[[nodiscard]] std::string dataNumber(double value, int decimals, char decimalSeparator);

} // namespace pongocad::tools
