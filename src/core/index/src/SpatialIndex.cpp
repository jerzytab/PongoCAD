#include <microcad/core/index/SpatialIndex.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace microcad::core::index {

namespace {

// Cell coordinates are clamped so the double -> int64 conversion is always
// defined. Clamping merges very distant cells, which keeps queries correct
// (they stay conservative) at the cost of extra candidates far from the origin.
constexpr double kCoordLimit = 1e15;

struct CellSpan {
    double x0{0.0};
    double y0{0.0};
    double x1{0.0};
    double y1{0.0};

    [[nodiscard]] double cellCount() const noexcept {
        return (x1 - x0 + 1.0) * (y1 - y0 + 1.0);
    }
};

std::optional<CellSpan> cellSpanOf(const geometry::BoundingBox& box, double cellSize) noexcept {
    if (!box.isValid()) {
        return std::nullopt;
    }
    const CellSpan span{
        std::floor(box.min.x / cellSize),
        std::floor(box.min.y / cellSize),
        std::floor(box.max.x / cellSize),
        std::floor(box.max.y / cellSize)
    };
    if (!std::isfinite(span.x0) || !std::isfinite(span.y0) ||
        !std::isfinite(span.x1) || !std::isfinite(span.y1)) {
        return std::nullopt;
    }
    return span;
}

std::int64_t toCell(double v) noexcept {
    return static_cast<std::int64_t>(std::clamp(v, -kCoordLimit, kCoordLimit));
}

void eraseKey(std::vector<SpatialIndex::Key>& keys, SpatialIndex::Key key) noexcept {
    const auto it = std::find(keys.begin(), keys.end(), key);
    if (it != keys.end()) {
        *it = keys.back();
        keys.pop_back();
    }
}

} // namespace

SpatialIndex::SpatialIndex(double cellSize)
    : cellSize_{cellSize} {
    if (!(cellSize > 0.0) || !std::isfinite(cellSize)) {
        throw std::invalid_argument{"SpatialIndex cell size must be positive and finite"};
    }
}

std::size_t SpatialIndex::CellCoordHash::operator()(const CellCoord& c) const noexcept {
    const auto hx = static_cast<std::uint64_t>(c.x) * 0x9E3779B97F4A7C15ULL;
    const auto hy = static_cast<std::uint64_t>(c.y) * 0xC2B2AE3D27D4EB4FULL;
    return static_cast<std::size_t>(hx ^ (hy >> 1U) ^ (hy << 63U));
}

SpatialIndex::CellRange SpatialIndex::cellRangeFor(const geometry::BoundingBox& box) const noexcept {
    const auto span = cellSpanOf(box, cellSize_);
    if (!span || span->cellCount() > static_cast<double>(kMaxCellsPerItem)) {
        return CellRange{};
    }
    return CellRange{
        CellCoord{toCell(span->x0), toCell(span->y0)},
        CellCoord{toCell(span->x1), toCell(span->y1)},
        true
    };
}

void SpatialIndex::insert(Key key, const geometry::BoundingBox& bounds) {
    remove(key);

    const CellRange range = cellRangeFor(bounds);
    if (range.bounded) {
        for (auto x = range.min.x; x <= range.max.x; ++x) {
            for (auto y = range.min.y; y <= range.max.y; ++y) {
                cells_[CellCoord{x, y}].push_back(key);
            }
        }
    } else {
        unbounded_.push_back(key);
    }
    items_.emplace(key, Item{bounds, range});
}

void SpatialIndex::unlinkFromCells(Key key, const CellRange& range) {
    for (auto x = range.min.x; x <= range.max.x; ++x) {
        for (auto y = range.min.y; y <= range.max.y; ++y) {
            const auto it = cells_.find(CellCoord{x, y});
            if (it == cells_.end()) {
                continue;
            }
            eraseKey(it->second, key);
            if (it->second.empty()) {
                cells_.erase(it);
            }
        }
    }
}

bool SpatialIndex::remove(Key key) {
    const auto it = items_.find(key);
    if (it == items_.end()) {
        return false;
    }
    if (it->second.cells.bounded) {
        unlinkFromCells(key, it->second.cells);
    } else {
        eraseKey(unbounded_, key);
    }
    items_.erase(it);
    return true;
}

void SpatialIndex::clear() noexcept {
    items_.clear();
    cells_.clear();
    unbounded_.clear();
}

geometry::BoundingBox SpatialIndex::boundsOf(Key key) const noexcept {
    const auto it = items_.find(key);
    return it != items_.end() ? it->second.bounds : geometry::BoundingBox{};
}

std::size_t SpatialIndex::size() const noexcept {
    return items_.size();
}

double SpatialIndex::cellSize() const noexcept {
    return cellSize_;
}

std::vector<SpatialIndex::Key> SpatialIndex::query(const geometry::BoundingBox& area) const {
    std::vector<Key> result;
    if (!area.isValid() || items_.empty()) {
        return result;
    }

    const auto span = cellSpanOf(area, cellSize_);
    // A query covering more cells than exist (e.g. a window around the whole
    // drawing) is cheaper as a plain scan of all items.
    if (!span || span->cellCount() > static_cast<double>(cells_.size())) {
        for (const auto& [key, item] : items_) {
            if (item.bounds.intersects(area)) {
                result.push_back(key);
            }
        }
        std::sort(result.begin(), result.end());
        return result;
    }

    for (const auto key : unbounded_) {
        if (items_.at(key).bounds.intersects(area)) {
            result.push_back(key);
        }
    }

    const auto x0 = toCell(span->x0);
    const auto x1 = toCell(span->x1);
    const auto y0 = toCell(span->y0);
    const auto y1 = toCell(span->y1);
    for (auto x = x0; x <= x1; ++x) {
        for (auto y = y0; y <= y1; ++y) {
            const auto cell = cells_.find(CellCoord{x, y});
            if (cell == cells_.end()) {
                continue;
            }
            for (const auto key : cell->second) {
                if (items_.at(key).bounds.intersects(area)) {
                    result.push_back(key);
                }
            }
        }
    }

    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

} // namespace microcad::core::index
