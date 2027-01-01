#pragma once

#include <pongocad/lisp/Value.hpp>

#include <array>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace pongocad::lisp {

using Point = std::array<double, 3>;
using FlatPoint = std::array<double, 2>; ///< of a light polyline

/// One pair of (entget): a code of DXF and what it says.
struct Group {
    int code{0};
    std::variant<std::int32_t, double, std::string, Point, FlatPoint, ObjectName> value{};

    [[nodiscard]] bool operator==(const Group&) const = default;
};
using Record = std::vector<Group>;

/// The first group of that code, or null.
[[nodiscard]] const Group* groupOf(const Record& record, int code) noexcept;
/// Whether an object passes the filter of (ssget), with its tests -4.
[[nodiscard]] bool passes(const Record& object, std::span<const Group> filter);

struct Selecting {
    enum class How { All, Window, Crossing, InPolygon, CrossingPolygon, Fence, Last, Previous, Implied, At };
    How how{How::All};
    std::vector<Point> points{}; ///< in the coordinate system of the user
    Record filter{};
    bool editable{false}; ///< leaves out what is on frozen and locked layers
};

/// The part of a block that was pointed at.
struct PointedPart {
    ObjectName part{};
    std::array<Point, 4> matrix{}; ///< the axes and the origin of the block in the drawing
    bool attribute{false};         ///< of the insert itself, so there is no matrix
};

/// A question of (vlax-curve-...). Points are in the coordinate system of the world.
struct CurveQuestion {
    enum class What {
        StartParam, EndParam, StartPoint, EndPoint, Area, IsClosed, PointAtParam, PointAtDistance, ParamAtDistance, DistanceAtParam,
        FirstDerivative, ParamAtPoint, DistanceAtPoint, ClosestPoint,
    };
    ObjectName object{};
    What what{What::StartParam};
    double number{0.0}; ///< a parameter or a distance
    Point point{};
};
/// Nothing when the object is no curve, or the place is not on it.
using CurveAnswer = std::variant<std::monostate, double, Point, bool>;

enum class Table { Layers, Linetypes, TextStyles, DimensionStyles, Blocks, Views, Other };

/// What programs read of the drawing and change in it. Nothing here waits for the user. A text in place of a value is the
/// reason for them, in their language.
class Drawing {
public:
    Drawing() = default;
    virtual ~Drawing() = default;
    Drawing(const Drawing&) = delete;
    Drawing& operator=(const Drawing&) = delete;

    [[nodiscard]] virtual std::optional<Record> record(const ObjectName& object) = 0;
    /// The one after `object`, going into blocks and inserts with attributes; without it the first one.
    [[nodiscard]] virtual std::optional<ObjectName> next(const std::optional<ObjectName>& object) = 0;
    [[nodiscard]] virtual std::optional<ObjectName> withHandle(const std::string& handle) = 0;

    /// By the name in the record. False: it cannot be so.
    [[nodiscard]] virtual std::expected<bool, std::string> change(const Record& record) = 0;
    /// `made` stays empty while more is to come (vertices, attributes, the objects of a block), or for a block.
    struct Made {
        bool good{false};
        std::optional<ObjectName> made{};
    };
    [[nodiscard]] virtual std::expected<Made, std::string> make(const Record& record) = 0;
    /// Erases the object, or brings back one that was erased so.
    virtual bool eraseOrRestore(const ObjectName& object) = 0;

    [[nodiscard]] virtual std::vector<ObjectName> select(const Selecting& what) = 0;
    /// Shows them as selected.
    virtual void setSelected(const std::vector<ObjectName>& objects) = 0;
    [[nodiscard]] virtual std::optional<PointedPart> partAt(const ObjectName& insert, const Point& at) = 0;

    [[nodiscard]] virtual CurveAnswer curve(const CurveQuestion& question) = 0;
    /// The corners of the text that the record describes, from its insertion point and not turned.
    [[nodiscard]] virtual std::optional<std::array<Point, 2>> textBox(const Record& record) = 0;

    [[nodiscard]] virtual std::vector<std::string> namesIn(Table table) = 0;
    [[nodiscard]] virtual std::optional<Record> entry(Table table, const std::string& name) = 0;
    [[nodiscard]] virtual std::optional<ObjectName> entryObject(Table table, const std::string& name) = 0;
};

} // namespace pongocad::lisp
