#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace pongocad::core::index {

/// Hashed uniform grid over axis-aligned bounding boxes.
///
/// Keys are opaque integers (the model stores EntityId values) so that this
/// module depends only on core_geometry. Queries are conservative at the
/// bounding-box level: callers still run exact geometric tests.
///
/// Items spanning more than kMaxCellsPerItem cells (or with non-finite
/// bounds) are kept in a separate list that every query scans, so one huge
/// circle cannot flood thousands of cells.
class SpatialIndex {
public:
    using Key = std::uint64_t;

    static constexpr double kDefaultCellSize = 50.0;
    static constexpr std::int64_t kMaxCellsPerItem = 256;

    SpatialIndex() = default;
    explicit SpatialIndex(double cellSize);

    /// Inserts the key, or moves it if it is already indexed.
    void insert(Key key, const geometry::BoundingBox& bounds);
    /// Returns false when the key was not indexed.
    bool remove(Key key);
    void clear() noexcept;

    /// Those it was put in with; invalid when the key is not indexed.
    [[nodiscard]] geometry::BoundingBox boundsOf(Key key) const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] double cellSize() const noexcept;

    /// Keys whose bounds intersect `area`, ascending and without duplicates.
    [[nodiscard]] std::vector<Key> query(const geometry::BoundingBox& area) const;

private:
    struct CellCoord {
        std::int64_t x{0};
        std::int64_t y{0};

        [[nodiscard]] constexpr bool operator==(const CellCoord&) const noexcept = default;
    };

    struct CellCoordHash {
        [[nodiscard]] std::size_t operator()(const CellCoord& c) const noexcept;
    };

    struct CellRange {
        CellCoord min{};
        CellCoord max{};
        bool bounded{false};
    };

    struct Item {
        geometry::BoundingBox bounds{};
        CellRange cells{};
    };

    [[nodiscard]] CellRange cellRangeFor(const geometry::BoundingBox& box) const noexcept;
    void unlinkFromCells(Key key, const CellRange& range);

    double cellSize_{kDefaultCellSize};
    std::unordered_map<Key, Item> items_{};
    std::unordered_map<CellCoord, std::vector<Key>, CellCoordHash> cells_{};
    std::vector<Key> unbounded_{};
};

} // namespace pongocad::core::index
