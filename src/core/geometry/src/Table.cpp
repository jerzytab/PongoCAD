#include <microcad/core/geometry/Table.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace microcad::core::geometry {

Table Table::make(std::size_t columnCount, std::size_t rowCount, double width, double height) {
    Table out;
    out.columns.assign(columnCount, width);
    out.rows.assign(rowCount, height);
    out.cells.resize(columnCount * rowCount);
    return out;
}

bool Table::isValid() const noexcept {
    const auto positive = [](double v) { return std::isfinite(v) && v > 0.0; };
    return !columns.empty() && !rows.empty() && cells.size() == columns.size() * rows.size() && positive(textHeight)
        && std::ranges::all_of(columns, positive) && std::ranges::all_of(rows, positive);
}

bool Table::operator==(const Table& o) const noexcept {
    return position.x == o.position.x && position.y == o.position.y && rotation.radians() == o.rotation.radians()
        && columns == o.columns && rows == o.rows && cells == o.cells && title == o.title && align == o.align
        && textHeight == o.textHeight && style == o.style;
}

void Table::insertRow(std::size_t at) {
    at = std::min(at, rows.size());
    const double size = rows[at > 0 ? at - 1 : 0];
    rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(at), size);
    cells.insert(cells.begin() + static_cast<std::ptrdiff_t>(at * columns.size()), columns.size(), std::string{});
}

void Table::insertColumn(std::size_t at) {
    at = std::min(at, columns.size());
    for (std::size_t row = rows.size(); row-- > 0;) {
        cells.insert(cells.begin() + static_cast<std::ptrdiff_t>(row * columns.size() + at), std::string{});
    }
    const double size = columns[at > 0 ? at - 1 : 0];
    columns.insert(columns.begin() + static_cast<std::ptrdiff_t>(at), size);
}

void Table::removeRow(std::size_t at) {
    if (rows.size() < 2 || at >= rows.size()) {
        return;
    }
    const auto first = cells.begin() + static_cast<std::ptrdiff_t>(at * columns.size());
    cells.erase(first, first + static_cast<std::ptrdiff_t>(columns.size()));
    rows.erase(rows.begin() + static_cast<std::ptrdiff_t>(at));
}

void Table::removeColumn(std::size_t at) {
    if (columns.size() < 2 || at >= columns.size()) {
        return;
    }
    if (title && at == 0) {
        cell(0, 1) = std::move(cell(0, 0)); // the title is not of this column
    }
    for (std::size_t row = rows.size(); row-- > 0;) {
        cells.erase(cells.begin() + static_cast<std::ptrdiff_t>(row * columns.size() + at));
    }
    columns.erase(columns.begin() + static_cast<std::ptrdiff_t>(at));
}

double Table::margin() const noexcept {
    return 0.4 * textHeight;
}

double Table::width() const noexcept {
    return std::accumulate(columns.begin(), columns.end(), 0.0);
}

double Table::height() const {
    double sum = 0.0;
    for (std::size_t row = 0; row < rows.size(); ++row) {
        sum += rowHeight(row);
    }
    return sum;
}

double Table::rowHeight(std::size_t row) const {
    double needed = rows[row];
    for (std::size_t column = 0; column < (title && row == 0 ? 1 : columns.size()); ++column) {
        if (!cell(row, column).empty()) {
            const auto text = textOf(row, column);
            const auto more = static_cast<double>(text.lines().size() - 1);
            needed = std::max(needed, text.height + more * text.lineSpacing() + 2.0 * margin());
        }
    }
    return needed;
}

Vec2 Table::at(double right, double down) const noexcept {
    return position + Vec2{right, -down}.rotated(rotation);
}

/// Not placed yet.
Text Table::textOf(std::size_t row, std::size_t column) const {
    Text text;
    text.style = style;
    text.height = textHeight;
    text.rotation = rotation;
    const bool wide = title && row == 0;
    const double room = (wide ? width() : columns[column]) - 2.0 * margin();
    text.content = wrapText(
        cell(row, column), textHeight * text.shownWidthFactor(), std::max(room, kDefaultEps), style.font
    );
    text.alignH = wide ? TextAlignH::Center : align;
    text.alignV = TextAlignV::Middle;
    return text;
}

TableParts Table::parts() const {
    TableParts out;
    const double wide = width();
    double top = 0.0;
    out.lines.emplace_back(at(0.0, 0.0), at(wide, 0.0));
    const double belowTitle = title ? rowHeight(0) : 0.0;
    for (std::size_t row = 0; row < rows.size(); ++row) {
        const double high = rowHeight(row);
        double left = 0.0;
        const bool whole = title && row == 0;
        for (std::size_t column = 0; column < (whole ? 1 : columns.size()); ++column) {
            const double span = whole ? wide : columns[column];
            if (cell(row, column).find_first_not_of(" \n") != std::string::npos) {
                auto text = textOf(row, column);
                const double x = text.alignH == TextAlignH::Left ? left + margin()
                    : text.alignH == TextAlignH::Center          ? left + 0.5 * span
                                                                 : left + span - margin();
                text.position = at(x, top + 0.5 * high);
                out.texts.push_back(std::move(text));
            }
            left += span;
        }
        top += high;
        out.lines.emplace_back(at(0.0, top), at(wide, top));
    }
    out.lines.emplace_back(at(0.0, 0.0), at(0.0, top));
    double x = 0.0;
    for (std::size_t column = 0; column + 1 < columns.size(); ++column) {
        x += columns[column];
        if (top > belowTitle) {
            out.lines.emplace_back(at(x, belowTitle), at(x, top));
        }
    }
    out.lines.emplace_back(at(wide, 0.0), at(wide, top));
    return out;
}

std::vector<Vec2> Table::corners() const {
    const double right = width();
    const double down = height();
    return {at(0.0, down), at(right, down), at(right, 0.0), at(0.0, 0.0)};
}

std::vector<Vec2> Table::gripPoints() const {
    std::vector<Vec2> out{position};
    double right = 0.0;
    for (const double size : columns) {
        out.push_back(at(right += size, 0.0));
    }
    double down = 0.0;
    for (std::size_t row = 0; row < rows.size(); ++row) {
        out.push_back(at(0.0, down += rowHeight(row)));
    }
    return out;
}

Table Table::withGripMoved(std::size_t grip, const Vec2& to) const {
    auto out = *this;
    const auto grips = gripPoints();
    if (grip == 0) {
        out.position = to;
    } else if (grip < grips.size()) {
        const auto moved = (to - grips[grip]).rotated(-rotation);
        const double least = 2.0 * margin();
        if (grip <= columns.size()) {
            out.columns[grip - 1] = std::max(columns[grip - 1] + moved.x, least);
        } else {
            const auto row = grip - 1 - columns.size();
            out.rows[row] = std::max(rowHeight(row) - moved.y, least);
        }
    }
    return out;
}

BoundingBox Table::boundingBox() const {
    BoundingBox box;
    for (const auto& corner : corners()) {
        box.expandToInclude(corner);
    }
    for (const auto& text : parts().texts) {
        box.expandToInclude(text.boundingBox()); // a long word may stick out
    }
    return box;
}

Vec2 Table::closestPoint(const Vec2& point) const {
    const auto drawn = parts();
    auto best = drawn.lines.front().closestPoint(point);
    const auto consider = [&](const Vec2& candidate) {
        if (candidate.distanceSquaredTo(point) < best.distanceSquaredTo(point)) {
            best = candidate;
        }
    };
    for (const auto& line : drawn.lines) {
        consider(line.closestPoint(point));
    }
    for (const auto& text : drawn.texts) {
        consider(text.closestPoint(point));
    }
    return best;
}

double Table::distanceToPoint(const Vec2& point) const {
    return closestPoint(point).distanceTo(point);
}

} // namespace microcad::core::geometry
