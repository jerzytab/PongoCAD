#include <pongocad/core/geometry/Table.hpp>

#include <pongocad/core/geometry/TableFormula.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <pongocad/core/text/Language.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <numeric>
#include <utility>

namespace pongocad::core::geometry {

namespace {

bool isBlank(const std::string& text) noexcept {
    return text.find_first_not_of(" \n") == std::string::npos;
}

bool overlap(const CellBlock& a, const CellBlock& b) noexcept {
    return a.row < b.row + b.rows && b.row < a.row + a.rows && a.column < b.column + b.columns
        && b.column < a.column + a.columns;
}

std::string written(double value, const TableStyle& style) {
    auto out = std::format("{:.{}f}", value, std::clamp(style.decimals, 0, 8));
    if (out.contains('.')) {
        out.erase(out.find_last_not_of('0') + 1);
        if (out.ends_with('.')) {
            out.pop_back();
        }
    }
    if (out == "-0") {
        out = "0";
    }
    std::ranges::replace(out, '.', style.decimalSeparator);
    return out;
}

/// The part of a merged cell along rows (or columns) after one came or went.
void adjust(std::size_t& first, std::size_t& count, std::size_t at, bool inserted) noexcept {
    if (inserted) {
        if (at <= first) {
            ++first;
        } else if (at < first + count) {
            ++count;
        }
    } else if (at < first) {
        --first;
    } else if (at < first + count) {
        --count;
    }
}

} // namespace

bool TableStyle::operator==(const TableStyle& o) const noexcept {
    return name == o.name && textStyle == o.textStyle && isClose(titleHeight, o.titleHeight)
        && isClose(headerHeight, o.headerHeight) && isClose(dataHeight, o.dataHeight) && isClose(margin, o.margin)
        && align == o.align && borders == o.borders && decimals == o.decimals && decimalSeparator == o.decimalSeparator;
}

Table Table::make(std::size_t columnCount, std::size_t rowCount, double width, double height) {
    Table out;
    out.columns.assign(columnCount, width);
    out.rows.assign(rowCount, height);
    out.cells.resize(columnCount * rowCount);
    return out;
}

bool Table::isValid() const {
    const auto positive = [](double v) { return std::isfinite(v) && v > 0.0; };
    const bool sizes = !columns.empty() && !rows.empty() && cells.size() == columns.size() * rows.size()
        && positive(scale) && positive(style.titleHeight) && positive(style.headerHeight) && positive(style.dataHeight)
        && std::isfinite(style.margin) && style.margin >= 0.0 && std::ranges::all_of(columns, positive)
        && std::ranges::all_of(rows, positive);
    if (!sizes) {
        return false;
    }
    std::vector<bool> taken(cells.size());
    return std::ranges::all_of(merged, [&](const CellBlock& b) {
        if (b.rows == 0 || b.columns == 0 || b.row >= rows.size() || b.column >= columns.size()
            || b.rows > rows.size() - b.row || b.columns > columns.size() - b.column || (title && b.row == 0)
            || (b.rows == 1 && b.columns == 1)) {
            return false;
        }
        for (std::size_t r = b.row; r < b.row + b.rows; ++r) {
            for (std::size_t c = b.column; c < b.column + b.columns; ++c) {
                if (taken[r * columns.size() + c]) {
                    return false;
                }
                taken[r * columns.size() + c] = true;
            }
        }
        return true;
    });
}

bool Table::operator==(const Table& o) const noexcept {
    return position.x == o.position.x && position.y == o.position.y && rotation.radians() == o.rotation.radians()
        && columns == o.columns && rows == o.rows && cells == o.cells && merged == o.merged && fields == o.fields && title == o.title
        && header == o.header && scale == o.scale && align == o.align && style == o.style;
}

std::vector<std::string> Table::shownCells() const {
    auto out = cells;
    std::vector<bool> visible(cells.size());
    for (const auto& block : blocks()) {
        visible[block.row * columns.size() + block.column] = true;
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (!visible[i]) {
            out[i].clear();
        }
    }
    if (std::ranges::none_of(out, isFormula)) {
        return out;
    }
    enum class State { Unknown, Running, Known };
    std::vector<State> states(cells.size());
    std::vector<CellValue> values(cells.size());
    int depth = 0;
    const std::function<CellValue(CellRef)> valueOf = [&](CellRef ref) -> CellValue {
        if (ref.row >= rows.size() || ref.column >= columns.size()) {
            return {CellValue::Kind::Error, 0.0};
        }
        const std::size_t i = ref.row * columns.size() + ref.column;
        constexpr int kDeepest = 100; // the stack is not endless
        if (states[i] == State::Running || (states[i] == State::Unknown && depth >= kDeepest)) {
            return {CellValue::Kind::Error, 0.0}; // it needs itself, or nearly
        }
        if (states[i] == State::Unknown) {
            const std::string& text = out[i];
            if (isFormula(text)) {
                states[i] = State::Running;
                ++depth;
                const auto result = evaluateFormula(text, valueOf);
                --depth;
                values[i] = result ? CellValue{CellValue::Kind::Number, *result} : CellValue{CellValue::Kind::Error, 0.0};
            } else if (const auto number = numberIn(text)) {
                values[i] = {CellValue::Kind::Number, *number};
            } else {
                values[i].kind = isBlank(text) ? CellValue::Kind::Blank : CellValue::Kind::Text;
            }
            states[i] = State::Known;
        }
        return values[i];
    };
    std::vector<std::string> results(out.size());
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (isFormula(out[i])) {
            const auto value = valueOf({i / columns.size(), i % columns.size()});
            results[i] = value.kind == CellValue::Kind::Number ? written(value.number, style) : std::string{text::shown("#ERROR!")};
        }
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (!results[i].empty()) {
            out[i] = std::move(results[i]);
        }
    }
    return out;
}

const TextField* Table::fieldAt(std::size_t row, std::size_t column) const noexcept {
    const auto it = std::ranges::find_if(fields, [&](const CellField& f) { return f.row == row && f.column == column; });
    return it != fields.end() ? &it->field : nullptr;
}

void Table::setField(std::size_t row, std::size_t column, std::optional<TextField> field) {
    std::erase_if(fields, [&](const CellField& f) { return f.row == row && f.column == column; });
    if (field) {
        fields.push_back({row, column, std::move(*field)});
    }
}

bool Table::writeFields(const std::function<std::optional<std::string>(const TextField&)>& lettersOf) {
    bool changed = false;
    for (const auto& f : fields) {
        auto fresh = lettersOf(f.field);
        if (fresh && *fresh != cell(f.row, f.column)) {
            cell(f.row, f.column) = std::move(*fresh);
            changed = true;
        }
    }
    return changed;
}

void Table::moveField(std::size_t fromRow, std::size_t fromColumn, std::size_t row, std::size_t column) {
    const auto* field = fieldAt(fromRow, fromColumn);
    setField(row, column, field != nullptr ? std::optional{*field} : std::nullopt);
    setField(fromRow, fromColumn, std::nullopt);
}

void Table::moveReferences(bool byRows, std::size_t at, bool inserted) {
    for (auto& text : cells) {
        if (isFormula(text)) {
            text = withMovedReferences(text, byRows, at, inserted);
        }
    }
    for (auto& block : merged) {
        adjust(byRows ? block.row : block.column, byRows ? block.rows : block.columns, at, inserted);
    }
    std::erase_if(fields, [&](CellField& f) {
        auto& place = byRows ? f.row : f.column;
        const bool gone = !inserted && place == at;
        if (!gone && place >= at) {
            place = inserted ? place + 1 : place - 1;
        }
        return gone;
    });
    std::erase_if(merged, [](const CellBlock& b) { return b.rows == 0 || b.columns == 0 || b.rows * b.columns == 1; });
}

void Table::insertRow(std::size_t at) {
    at = std::min(at, rows.size());
    if (title && at == 0) {
        at = std::min<std::size_t>(1, rows.size()); // the title stays the first
    }
    const double size = rows[at > 0 ? at - 1 : 0];
    rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(at), size);
    cells.insert(cells.begin() + static_cast<std::ptrdiff_t>(at * columns.size()), columns.size(), std::string{});
    moveReferences(true, at, true);
}

void Table::insertColumn(std::size_t at) {
    at = std::min(at, columns.size());
    for (std::size_t row = rows.size(); row-- > 0;) {
        cells.insert(cells.begin() + static_cast<std::ptrdiff_t>(row * columns.size() + at), std::string{});
    }
    const double size = columns[at > 0 ? at - 1 : 0];
    columns.insert(columns.begin() + static_cast<std::ptrdiff_t>(at), size);
    if (title && at == 0) {
        std::swap(cell(0, 0), cell(0, 1));
    }
    moveReferences(false, at, true);
    if (title && at == 0) {
        moveField(0, 1, 0, 0);
    }
}

void Table::removeRow(std::size_t at) {
    if (rows.size() < 2 || at >= rows.size()) {
        return;
    }
    // The text of a merged cell lives on in what is left of it.
    for (const auto& block : merged) {
        if (block.row == at && block.rows > 1) {
            cell(at + 1, block.column) = std::move(cell(at, block.column));
            moveField(at, block.column, at + 1, block.column);
        }
    }
    const auto first = cells.begin() + static_cast<std::ptrdiff_t>(at * columns.size());
    cells.erase(first, first + static_cast<std::ptrdiff_t>(columns.size()));
    rows.erase(rows.begin() + static_cast<std::ptrdiff_t>(at));
    if (title && at == 0) {
        title = false;
    }
    moveReferences(true, at, false);
}

void Table::removeColumn(std::size_t at) {
    if (columns.size() < 2 || at >= columns.size()) {
        return;
    }
    if (title && at == 0) {
        cell(0, 1) = std::move(cell(0, 0)); // the title is not of this column
        moveField(0, 0, 0, 1);
    }
    for (const auto& block : merged) {
        if (block.column == at && block.columns > 1) {
            cell(block.row, at + 1) = std::move(cell(block.row, at));
            moveField(block.row, at, block.row, at + 1);
        }
    }
    for (std::size_t row = rows.size(); row-- > 0;) {
        cells.erase(cells.begin() + static_cast<std::ptrdiff_t>(row * columns.size() + at));
    }
    columns.erase(columns.begin() + static_cast<std::ptrdiff_t>(at));
    moveReferences(false, at, false);
}

void Table::setTitle(bool on) {
    title = on;
    if (on) {
        std::erase_if(merged, [](const CellBlock& b) { return b.row == 0; });
    }
}

CellBlock Table::blockAt(std::size_t row, std::size_t column) const noexcept {
    if (title && row == 0) {
        return {0, 0, 1, columns.size()};
    }
    const auto it = std::ranges::find_if(merged, [&](const CellBlock& b) { return b.contains(row, column); });
    return it != merged.end() ? *it : CellBlock{row, column, 1, 1};
}

void Table::merge(CellBlock block) {
    if (title && block.row == 0) {
        ++block.row;
        block.rows -= block.rows > 0 ? 1 : 0;
    }
    if (block.row >= rows.size() || block.column >= columns.size()) {
        return;
    }
    block.rows = std::min(block.rows, rows.size() - block.row);
    block.columns = std::min(block.columns, columns.size() - block.column);
    if (block.rows * block.columns < 2) {
        return;
    }
    for (bool grown = true; grown;) {
        grown = false;
        for (auto it = merged.begin(); it != merged.end();) {
            if (!overlap(*it, block)) {
                ++it;
                continue;
            }
            const auto bottom = std::max(block.row + block.rows, it->row + it->rows);
            const auto right = std::max(block.column + block.columns, it->column + it->columns);
            block.row = std::min(block.row, it->row);
            block.column = std::min(block.column, it->column);
            block.rows = bottom - block.row;
            block.columns = right - block.column;
            it = merged.erase(it);
            grown = true;
        }
    }
    std::string together;
    std::optional<TextField> field; // stays when it is all there is
    std::size_t texts = 0;
    for (std::size_t r = block.row; r < block.row + block.rows; ++r) {
        for (std::size_t c = block.column; c < block.column + block.columns; ++c) {
            auto text = std::exchange(cell(r, c), {});
            if (!isBlank(text)) {
                const auto* own = fieldAt(r, c);
                field = ++texts == 1 && own != nullptr ? std::optional{*own} : std::nullopt;
                together += (together.empty() ? "" : "\n") + text;
            }
        }
    }
    std::erase_if(fields, [&](const CellField& f) { return block.contains(f.row, f.column); });
    setField(block.row, block.column, std::move(field));
    cell(block.row, block.column) = std::move(together);
    merged.push_back(block);
    std::ranges::sort(merged, {}, [](const CellBlock& b) { return std::pair{b.row, b.column}; });
}

void Table::split(std::size_t row, std::size_t column) {
    std::erase_if(merged, [&](const CellBlock& b) { return b.contains(row, column); });
}

double Table::width() const noexcept {
    return std::accumulate(columns.begin(), columns.end(), 0.0);
}

double Table::height() const {
    const auto heights = rowHeights();
    return std::accumulate(heights.begin(), heights.end(), 0.0);
}

std::vector<CellBlock> Table::blocks() const {
    std::vector<bool> covered(cells.size());
    std::vector<const CellBlock*> starts(cells.size());
    const CellBlock wide{0, 0, 1, columns.size()};
    const auto place = [&](const CellBlock& b) {
        for (std::size_t r = b.row; r < b.row + b.rows; ++r) {
            for (std::size_t c = b.column; c < b.column + b.columns; ++c) {
                covered[r * columns.size() + c] = true;
            }
        }
        starts[b.row * columns.size() + b.column] = &b;
    };
    std::ranges::for_each(merged, place);
    if (title) {
        place(wide);
    }
    std::vector<CellBlock> out;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        if (starts[i] != nullptr) {
            out.push_back(*starts[i]);
        } else if (!covered[i]) {
            out.push_back({i / columns.size(), i % columns.size(), 1, 1});
        }
    }
    return out;
}

std::vector<double> Table::rowHeights() const {
    return heightsFor(blocks(), shownCells());
}

std::vector<double> Table::heightsFor(
    const std::vector<CellBlock>& all, const std::vector<std::string>& shown
) const {
    auto out = rows;
    const auto grow = [&](const CellBlock& b) {
        const auto& content = shown[b.row * columns.size() + b.column];
        if (content.empty()) {
            return;
        }
        const auto text = textOf(b, content);
        const auto more = static_cast<double>(text.lines().size() - 1);
        const double needed = text.height + more * text.lineSpacing() + 2.0 * margin();
        const auto first = out.begin() + static_cast<std::ptrdiff_t>(b.row);
        const auto end = first + static_cast<std::ptrdiff_t>(b.rows);
        *(end - 1) += std::max(needed - std::accumulate(first, end, 0.0), 0.0);
    };
    for (const bool single : {true, false}) { // the high ones take what is left
        for (const auto& block : all) {
            if ((block.rows == 1) == single) {
                grow(block);
            }
        }
    }
    return out;
}

Vec2 Table::at(double right, double down) const noexcept {
    return position + Vec2{right, -down}.rotated(rotation);
}

Text Table::textOf(const CellBlock& block, const std::string& content) const {
    const bool isTitle = title && block.row == 0;
    const bool isHeader = header && block.row == (title ? 1U : 0U);
    Text text;
    text.style = style.textStyle;
    text.height = scale * (isTitle ? style.titleHeight : isHeader ? style.headerHeight : style.dataHeight);
    text.rotation = rotation;
    const auto first = columns.begin() + static_cast<std::ptrdiff_t>(block.column);
    const double room = std::accumulate(first, first + static_cast<std::ptrdiff_t>(block.columns), 0.0) - 2.0 * margin();
    text.content = wrapText(
        content, text.height * text.shownWidthFactor(), std::max(room, kDefaultEps), text.style.font
    );
    text.alignH = isTitle || isHeader ? TextAlignH::Center : align.value_or(style.align);
    text.alignV = TextAlignV::Middle;
    return text;
}

TableParts Table::parts() const {
    const auto all = blocks();
    const auto shown = shownCells();
    const auto heights = heightsFor(all, shown);
    const std::size_t wide = columns.size();
    std::vector<double> x(wide + 1);
    std::partial_sum(columns.begin(), columns.end(), x.begin() + 1);
    std::vector<double> y(rows.size() + 1);
    std::partial_sum(heights.begin(), heights.end(), y.begin() + 1);

    TableParts out;
    std::vector<std::size_t> owner(cells.size());
    for (std::size_t i = 0; i < all.size(); ++i) {
        const auto& b = all[i];
        for (std::size_t r = b.row; r < b.row + b.rows; ++r) {
            std::fill_n(owner.begin() + static_cast<std::ptrdiff_t>(r * wide + b.column), b.columns, i);
        }
        const auto& content = shown[b.row * wide + b.column];
        if (isBlank(content)) {
            continue;
        }
        auto text = textOf(b, content);
        if (const auto* field = fieldAt(b.row, b.column)) {
            TextFormat format;
            format.field = *field;
            text.setRuns({{0, text.content.size(), std::move(format)}});
        }
        const double left = x[b.column];
        const double right = x[b.column + b.columns];
        const double across = text.alignH == TextAlignH::Left ? left + margin()
            : text.alignH == TextAlignH::Center               ? 0.5 * (left + right)
                                                              : right - margin();
        text.position = at(across, 0.5 * (y[b.row] + y[b.row + b.rows]));
        out.texts.push_back(std::move(text));
    }
    if (style.borders == TableBorders::None) {
        return out;
    }
    const std::size_t top = (title ? 1U : 0U) + (header ? 1U : 0U);
    const auto isLine = [&](bool outer, std::size_t before, std::size_t after, bool underTop) {
        return outer || ((style.borders == TableBorders::All || underTop) && owner[before] != owner[after]);
    };
    // Neighbouring pieces make one line.
    const auto run = [&](std::size_t count, auto drawn, auto add) {
        for (std::size_t from = 0; from < count;) {
            std::size_t to = from;
            while (to < count && drawn(to)) {
                ++to;
            }
            if (to > from) {
                add(from, to);
            }
            from = to + 1;
        }
    };
    for (std::size_t r = 0; r <= rows.size(); ++r) {
        run(wide, [&](std::size_t c) {
                return isLine(r == 0 || r == rows.size(), (r - 1) * wide + c, r * wide + c, r <= top);
            },
            [&](std::size_t from, std::size_t to) { out.lines.emplace_back(at(x[from], y[r]), at(x[to], y[r])); });
    }
    for (std::size_t c = 0; c <= wide; ++c) {
        run(rows.size(), [&](std::size_t r) {
                return isLine(c == 0 || c == wide, r * wide + c - 1, r * wide + c, false);
            },
            [&](std::size_t from, std::size_t to) { out.lines.emplace_back(at(x[c], y[from]), at(x[c], y[to])); });
    }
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
    const auto heights = rowHeights();
    double down = 0.0;
    for (std::size_t row = 0; row < rows.size(); ++row) {
        out.push_back(at(0.0, down += heights[row]));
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
        const double least = std::max(2.0 * margin(), 0.5 * textHeight());
        if (grip <= columns.size()) {
            out.columns[grip - 1] = std::max(columns[grip - 1] + moved.x, least);
        } else {
            const auto row = grip - 1 - columns.size();
            out.rows[row] = std::max(rowHeights()[row] - moved.y, least);
        }
    }
    return out;
}

BoundingBox Table::boundingBox() const {
    BoundingBox box;
    for (const auto& corner : corners()) {
        box.expandToInclude(corner);
    }
    for (const auto made = parts(); const auto& text : made.texts) {
        box.expandToInclude(text.boundingBox()); // a long word may stick out
    }
    return box;
}

Vec2 Table::closestPoint(const Vec2& point) const {
    auto drawn = parts();
    if (drawn.lines.empty() && drawn.texts.empty()) {
        const auto frame = corners(); // nothing to see, but it can still be picked
        for (std::size_t i = 0; i < frame.size(); ++i) {
            drawn.lines.emplace_back(frame[i], frame[(i + 1) % frame.size()]);
        }
    }
    auto best = drawn.lines.empty() ? drawn.texts.front().closestPoint(point) : drawn.lines.front().closestPoint(point);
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

} // namespace pongocad::core::geometry
