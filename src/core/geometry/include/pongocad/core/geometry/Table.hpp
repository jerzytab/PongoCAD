#pragma once

#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Text.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace pongocad::core::geometry {

enum class TableBorders {
    All,
    Frame, ///< around the table and under the title and the header
    None,
};

/// How tables look, as DimensionStyle does it for dimensions.
struct TableStyle {
    std::string name{"Standard"};
    TextStyle textStyle{};
    double titleHeight{3.5}; ///< of the text
    double headerHeight{2.5};
    double dataHeight{2.5};
    double margin{1.0}; ///< between a text and the lines
    TextAlignH align{TextAlignH::Left}; ///< of the data; the rest is centred
    TableBorders borders{TableBorders::All};
    int decimals{2}; ///< at most, in the results of formulas
    char decimalSeparator{','};

    [[nodiscard]] bool operator==(const TableStyle& other) const noexcept;
};

/// Neighbouring cells shown as one, with the text of the upper left one.
struct CellBlock {
    std::size_t row{0};
    std::size_t column{0};
    std::size_t rows{1};
    std::size_t columns{1};

    [[nodiscard]] bool operator==(const CellBlock&) const noexcept = default;
    [[nodiscard]] bool contains(std::size_t r, std::size_t c) const noexcept {
        return r >= row && r < row + rows && c >= column && c < column + columns;
    }
};

/// A cell whose text is written by the model, see TextField.
struct CellField {
    std::size_t row{0};
    std::size_t column{0};
    TextField field{};

    [[nodiscard]] bool operator==(const CellField&) const = default;
};

/// What there is to draw of a table.
struct TableParts {
    std::vector<LineSegment> lines;
    std::vector<Text> texts; ///< of the cells that are not empty
};

/// Rows and columns of texts, hanging down from `position`. Texts are broken
/// to the width of their column, and a row grows with its texts. A text
/// beginning with "=" is a formula (see TableFormula.hpp).
struct Table {
    Vec2 position{};                  ///< the upper left corner
    Angle rotation{};
    std::vector<double> columns{};    ///< widths
    std::vector<double> rows{};       ///< heights; at least, see rowHeights()
    std::vector<std::string> cells{}; ///< row by row, columns.size() in each
    std::vector<CellBlock> merged{};  ///< besides the title; none overlap
    std::vector<CellField> fields{};  ///< one a cell at most
    bool title{false};                ///< the first row is one wide cell
    bool header{false};               ///< the next one names the columns
    double scale{1.0};                ///< of the sizes in the style
    std::optional<TextAlignH> align{}; ///< of the data, instead of the style's
    TableStyle style{};               ///< a copy

    [[nodiscard]] static Table make(std::size_t columns, std::size_t rows, double width, double height);
    [[nodiscard]] bool operator==(const Table& other) const noexcept; ///< exactly the same
    /// Sizes, the number of cells and the merged ones make sense.
    [[nodiscard]] bool isValid() const;

    [[nodiscard]] std::string& cell(std::size_t row, std::size_t column) { return cells[row * columns.size() + column]; }
    [[nodiscard]] const std::string& cell(std::size_t row, std::size_t column) const {
        return cells[row * columns.size() + column];
    }
    /// What is drawn: results in place of formulas ("#ERROR!" without one), and
    /// nothing in cells covered by a merged one.
    [[nodiscard]] std::vector<std::string> shownCells() const;

    [[nodiscard]] const TextField* fieldAt(std::size_t row, std::size_t column) const noexcept;
    void setField(std::size_t row, std::size_t column, std::optional<TextField> field);
    /// As Text::writeFields().
    bool writeFields(const std::function<std::optional<std::string>(const TextField&)>& lettersOf);

    /// The new row or column takes the size of the one before it. Formulas and
    /// merged cells follow what they refer to.
    void insertRow(std::size_t at);
    void insertColumn(std::size_t at);
    /// The last one stays.
    void removeRow(std::size_t at);
    void removeColumn(std::size_t at);

    void setTitle(bool on);
    /// The merged cells at a place, or the one that is there.
    [[nodiscard]] CellBlock blockAt(std::size_t row, std::size_t column) const noexcept;
    /// With all merged cells it touches; their texts are put together. The
    /// title stays on its own.
    void merge(CellBlock block);
    void split(std::size_t row, std::size_t column);

    [[nodiscard]] double textHeight() const noexcept { return style.dataHeight * scale; }
    [[nodiscard]] double margin() const noexcept { return style.margin * scale; }
    [[nodiscard]] double width() const noexcept;
    [[nodiscard]] double height() const;
    [[nodiscard]] std::vector<double> rowHeights() const;
    [[nodiscard]] double rowHeight(std::size_t row) const { return rowHeights()[row]; }

    [[nodiscard]] TableParts parts() const;
    /// Counter-clockwise from the lower left one.
    [[nodiscard]] std::vector<Vec2> corners() const;

    /// The position, the right end of every column and the bottom of every row.
    [[nodiscard]] std::vector<Vec2> gripPoints() const;
    [[nodiscard]] Table withGripMoved(std::size_t grip, const Vec2& to) const;

    [[nodiscard]] BoundingBox boundingBox() const;
    /// On a line or in the frame of a text.
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const;

private:
    [[nodiscard]] Vec2 at(double right, double down) const noexcept; ///< from the position
    /// One block for every visible cell, row by row.
    [[nodiscard]] std::vector<CellBlock> blocks() const;
    [[nodiscard]] Text textOf(const CellBlock& block, const std::string& content) const; ///< not placed yet
    [[nodiscard]] std::vector<double> heightsFor(
        const std::vector<CellBlock>& blocks, const std::vector<std::string>& shown
    ) const;
    /// The field of a cell goes with its text to another one.
    void moveField(std::size_t fromRow, std::size_t fromColumn, std::size_t row, std::size_t column);
    void moveReferences(bool rows, std::size_t at, bool inserted);
};

} // namespace pongocad::core::geometry
