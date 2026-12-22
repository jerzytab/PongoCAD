#pragma once

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Text.hpp>
#include <microcad/core/geometry/Vec2.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace microcad::core::geometry {

/// What there is to draw of a table.
struct TableParts {
    std::vector<LineSegment> lines;
    std::vector<Text> texts; ///< of the cells that are not empty
};

/// Rows and columns of texts, hanging down from `position`. Texts are broken
/// to the width of their column, and a row grows with its texts.
struct Table {
    Vec2 position{};                ///< the upper left corner
    Angle rotation{};
    std::vector<double> columns{};  ///< widths
    std::vector<double> rows{};     ///< heights; at least, see rowHeight()
    std::vector<std::string> cells{}; ///< row by row, columns.size() in each
    bool title{false};              ///< the first row is one wide, centred cell
    TextAlignH align{TextAlignH::Left};
    double textHeight{2.5};
    TextStyle style{};

    [[nodiscard]] static Table make(std::size_t columns, std::size_t rows, double width, double height);
    [[nodiscard]] bool operator==(const Table& other) const noexcept; ///< exactly the same
    /// Sizes and the number of cells make sense.
    [[nodiscard]] bool isValid() const noexcept;

    [[nodiscard]] std::string& cell(std::size_t row, std::size_t column) { return cells[row * columns.size() + column]; }
    [[nodiscard]] const std::string& cell(std::size_t row, std::size_t column) const {
        return cells[row * columns.size() + column];
    }
    /// The new row or column takes the size of the one before it.
    void insertRow(std::size_t at);
    void insertColumn(std::size_t at);
    /// The last one stays.
    void removeRow(std::size_t at);
    void removeColumn(std::size_t at);

    [[nodiscard]] double margin() const noexcept; ///< between a text and the lines
    [[nodiscard]] double width() const noexcept;
    [[nodiscard]] double height() const;
    [[nodiscard]] double rowHeight(std::size_t row) const;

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
    /// `right` and `down` from the position.
    [[nodiscard]] Vec2 at(double right, double down) const noexcept;
    [[nodiscard]] Text textOf(std::size_t row, std::size_t column) const;
};

} // namespace microcad::core::geometry
