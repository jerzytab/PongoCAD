#include <pongocad/io/geo/Gml.hpp>

#include "Arcs.hpp"
#include "FieldKinds.hpp"
#include "FieldNames.hpp"
#include "SamePoint.hpp"
#include "Xml.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <iterator>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>

namespace pongocad::io::geo {

namespace {

using core::geometry::Vec2;
using Kind = Feature::Kind;
using Line = std::vector<Vec2>;
namespace model = core::model;

constexpr int kDeepest = 32;
constexpr const char* kNotGml = "This is not a GML file.";

template <std::size_t N>
bool isOneOf(std::string_view name, const std::array<std::string_view, N>& names) noexcept {
    return std::ranges::contains(names, name);
}

/// Values of the properties of objects.
bool isShape(std::string_view name) noexcept {
    constexpr auto kShapes = std::to_array<std::string_view>({
        "Point", "MultiPoint", "LineString", "MultiLineString", "Curve", "CompositeCurve", "OrientableCurve", "MultiCurve", "Polygon", "MultiPolygon", "Surface",
        "CompositeSurface", "OrientableSurface", "MultiSurface", "PolyhedralSurface", "TriangulatedSurface", "MultiGeometry", "GeometricComplex",
    });
    return isOneOf(name, kShapes);
}

/// Says where the object is, but not what it looks like, or is about the file.
bool isSkipped(std::string_view name) noexcept {
    return name == "boundedBy" || name == "metaDataProperty";
}

/// "EPSG:2178" of all the ways in which programs write it. Others stay as they are.
std::string systemNamed(std::string_view name) {
    if (name.contains("CRS84")) {
        return "OGC:CRS84";
    }
    constexpr std::string_view kList{"EPSG"};
    auto at = name.find(kList);
    at = at == std::string_view::npos ? name.find("epsg") : at;
    if (at == std::string_view::npos) {
        return std::string{name};
    }
    auto number = name.substr(at + kList.size());
    number = number.substr(0, number.find(',')); // the system of heights may follow
    number = number.substr(number.find_last_of(":/#") + 1);
    const bool isNumber = !number.empty() && number.find_first_not_of("0123456789") == std::string_view::npos;
    return isNumber ? "EPSG:" + std::string{number} : std::string{name};
}

/// "urn:ogc:def:crs:EPSG::2178" and "http://www.opengis.net/def/crs/EPSG/0/2178", but not "EPSG:2178".
bool isByStandard(std::string_view name) noexcept {
    return name.starts_with("urn:") || name.contains("/def/crs/");
}

/// Joins pieces of a line, whichever way they run.
void join(Line& out, Line next) {
    if (out.empty() || next.empty()) {
        out.insert(out.end(), next.begin(), next.end());
        return;
    }
    const bool fromStart = !isSame(out.back(), next.front()) && !isSame(out.back(), next.back());
    if (fromStart && (isSame(out.front(), next.front()) || isSame(out.front(), next.back()))) {
        std::ranges::reverse(out);
    }
    if (isSame(out.back(), next.back()) && !isSame(out.back(), next.front())) {
        std::ranges::reverse(next);
    }
    out.insert(out.end(), next.begin() + (isSame(out.back(), next.front()) ? 1 : 0), next.end());
}

void dropRepeated(Line& line) {
    const auto rest = std::ranges::unique(line, isSame);
    line.erase(rest.begin(), rest.end());
}

/// What holds for all shapes within an element.
struct Frame {
    std::string_view system{};
    std::size_t numbers{2}; ///< of one point

    [[nodiscard]] Frame within(const XmlElement& element) const noexcept {
        Frame out{*this};
        if (const auto name = attribute(element, "srsName"); !name.empty()) {
            out.system = name;
        }
        if (const auto count = attribute(element, "srsDimension"); !count.empty()) {
            out.numbers = count == "3" ? 3 : 2;
        }
        return out;
    }
};

/// Of one object, by kinds.
struct Shapes {
    std::vector<Line> points{};
    std::vector<Line> lines{};
    std::vector<Line> areas{};

    [[nodiscard]] int best() const noexcept { return !areas.empty() ? 3 : !lines.empty() ? 2 : !points.empty() ? 1 : 0; }
};

/// The objects of a file, one after another.
class Objects {
public:
    explicit Objects(std::string_view text) : letters_{lettersOfXml(text)} {
        auto rest = text;
        if (const auto root = takeElement(rest)) {
            inside_ = root->inside;
            found_ = true;
            any_ = root->name.ends_with("FeatureCollection"); // it may be empty
            eachChild(inside_, [&](const XmlElement& child) {
                if (child.name == "boundedBy") {
                    auto within = child.inside;
                    frame_ = frame_.within(takeElement(within).value_or(XmlElement{}));
                }
                return child.name == "boundedBy" || !isMember(child.name);
            });
            each([&](const XmlElement&) {
                any_ = true;
                return false;
            });
        } else {
            auto start = text;
            isCut_ = takeTag(start).has_value();
        }
    }

    /// Empty when it is one.
    [[nodiscard]] std::string trouble() const {
        return isCut_ ? "The file could not be read to its end." : found_ && any_ ? "" : kNotGml;
    }
    [[nodiscard]] Letters letters() const noexcept { return letters_; }
    [[nodiscard]] const Frame& frame() const noexcept { return frame_; }

    /// Calls visit(object); stops when it gives false.
    template <typename Visit>
    void each(Visit visit) const {
        walk(inside_, visit, 0);
    }

    [[nodiscard]] static bool hasShape(std::string_view inside, int depth = 0) {
        bool found = false;
        eachChild(inside, [&](const XmlElement& child) {
            found = isShape(child.name) || (depth < kDeepest && !isSkipped(child.name) && hasShape(child.inside, depth + 1));
            return !found;
        });
        return found;
    }

    /// The first kind whose objects have shapes, when none is named.
    [[nodiscard]] std::string kindOr(std::string_view kind) const {
        std::string out{kind};
        if (out.empty()) {
            each([&](const XmlElement& object) {
                out = hasShape(object.inside) ? object.name : std::string_view{};
                return out.empty();
            });
        }
        return out;
    }

private:
    /// member, featureMember, featureMembers, cityObjectMember.
    static bool isMember(std::string_view name) noexcept { return name.ends_with("ember") || name.ends_with("embers"); }

    template <typename Visit>
    static bool walk(std::string_view inside, Visit& visit, int depth) {
        bool goes = true;
        eachChild(inside, [&](const XmlElement& child) {
            if (isMember(child.name)) {
                eachChild(child.inside, [&](const XmlElement& object) {
                    const bool many = object.name.ends_with("FeatureCollection"); // an answer to several questions
                    goes = !many ? visit(object) : depth >= kDeepest || walk(object.inside, visit, depth + 1);
                    return goes;
                });
            }
            return goes;
        });
        return goes;
    }

    Letters letters_;
    std::string_view inside_{};
    Frame frame_{};
    bool found_{false};
    bool any_{false};
    bool isCut_{false};
};

/// Elements that others point at, as neighbours share a border.
class References {
public:
    explicit References(std::string_view text) noexcept : text_{text} {}

    /// `element` itself when it points nowhere; nullopt when that is not in the file.
    std::optional<XmlElement> resolved(const XmlElement& element) {
        const auto link = attribute(element, "href");
        if (link.empty() || !takesNothing(element.inside)) {
            return element;
        }
        if (!link.starts_with('#')) {
            return std::nullopt;
        }
        collect();
        const auto at = places_.find(link.substr(1));
        if (at == places_.end()) {
            return std::nullopt;
        }
        auto rest = text_.substr(at->second);
        const auto out = takeElement(rest);
        followed_ += out ? out->inside.size() + 1 : 0;
        constexpr std::size_t kMost = 20; // times the file; a damaged one could point in circles
        return followed_ / kMost > text_.size() + 1000 ? std::nullopt : out;
    }

private:
    static bool takesNothing(std::string_view inside) noexcept { return !takeTag(inside).has_value(); }

    void collect() {
        if (std::exchange(collected_, true)) {
            return;
        }
        auto rest = text_;
        while (const auto tag = takeTag(rest)) {
            if (const auto id = attribute(*tag, "id"); !id.empty()) {
                places_.try_emplace(id, text_.rfind('<', static_cast<std::size_t>(tag->name.data() - text_.data())));
            }
        }
    }

    std::string_view text_;
    std::unordered_map<std::string_view, std::size_t> places_{};
    std::size_t followed_{0};
    bool collected_{false};
};

class Reader {
public:
    Reader(std::string_view text, const NorthFirst& isNorthFirst, const Area& area)
        : objects_{text}, references_{text}, isNorthFirst_{isNorthFirst}, area_{area} {}

    std::expected<FeatureSet, std::string> read(std::string_view wanted) {
        if (auto trouble = objects_.trouble(); !trouble.empty()) {
            return std::unexpected{std::move(trouble)};
        }
        const auto kind = objects_.kindOr(wanted);
        bool found = false;
        objects_.each([&](const XmlElement& object) {
            if (object.name == kind) {
                found = true;
                add(object);
            }
            return vertices_ <= kMostVertices;
        });
        if (vertices_ > kMostVertices) {
            return std::unexpected{"There is too much in this file. Set the project area first."};
        }
        if (!found && !wanted.empty()) {
            return std::unexpected{"This layer is no longer in the file."};
        }
        if (out_.system.empty()) {
            out_.system = systemNamed(objects_.frame().system);
        }
        finishFields(out_, seen_);
        return std::move(out_);
    }

private:
    void add(const XmlElement& object) {
        broken_ = false;
        Shapes shapes;
        lookForShapes(object.inside, objects_.frame().within(object), shapes, 0);
        std::vector<Feature> found;
        for (auto [kind, parts] : {std::pair{Kind::Areas, &shapes.areas}, std::pair{Kind::Lines, &shapes.lines}, std::pair{Kind::Points, &shapes.points}}) {
            if (!parts->empty()) {
                found.push_back({kind, std::move(*parts), {}});
            }
        }
        if (broken_ || found.empty()) {
            ++out_.leftOut;
            return;
        }
        std::erase_if(found, [&](const Feature& one) { return area_ && !area_->intersects(one.boundingBox()); });
        if (found.empty()) {
            return;
        }
        values_.assign(seen_.size(), {});
        lookForValues(object.inside, {}, 0);
        for (auto& one : found) {
            for (const auto& part : one.parts) {
                vertices_ += part.size();
            }
            one.values = values_;
            out_.features.push_back(std::move(one));
        }
    }

    /// Of several, as an outline and the place of its number, the one that shows most.
    void lookForShapes(std::string_view inside, const Frame& frame, Shapes& best, int depth) {
        eachChild(inside, [&](const XmlElement& child) {
            if (isShape(child.name)) {
                Shapes one;
                take(child, frame, one, depth);
                if (one.best() > best.best()) {
                    best = std::move(one);
                }
            } else if (!isSkipped(child.name) && depth < kDeepest) {
                lookForShapes(child.inside, frame.within(child), best, depth + 1);
            }
            return true;
        });
    }

    void take(const XmlElement& written, const Frame& outer, Shapes& out, int depth) {
        const auto resolved = references_.resolved(written);
        if (!resolved || depth > kDeepest) {
            broken_ = true;
            return;
        }
        const auto& element = *resolved;
        const auto frame = outer.within(element);
        constexpr auto kLines = std::to_array<std::string_view>({"LineString", "Curve", "CompositeCurve", "OrientableCurve"});
        constexpr auto kAreas = std::to_array<std::string_view>({"Polygon", "PolygonPatch", "Rectangle", "Triangle"});
        constexpr auto kUnread = std::to_array<std::string_view>({"Solid", "MultiSolid", "CompositeSolid", "Sphere", "Cone", "Cylinder"});
        if (element.name == "Point") {
            for (const auto& p : positions(element, frame)) {
                out.points.push_back({p});
            }
        } else if (isOneOf(element.name, kLines)) {
            auto line = curve(element, frame, depth);
            dropRepeated(line);
            if (line.size() > 1) {
                out.lines.push_back(std::move(line));
            }
        } else if (isOneOf(element.name, kAreas)) {
            eachChild(element.inside, [&](const XmlElement& border) { // exterior, interior, outerBoundaryIs
                auto ring = curve(border, frame.within(border), depth + 1);
                dropRepeated(ring);
                if (ring.size() > 1 && isSame(ring.front(), ring.back())) {
                    ring.pop_back();
                }
                if (ring.size() > 2) {
                    out.areas.push_back(std::move(ring));
                }
                return true;
            });
        } else if (isOneOf(element.name, kUnread)) {
            broken_ = true;
        } else {
            eachChild(element.inside, [&](const XmlElement& child) {
                if (!isSkipped(child.name)) {
                    take(child, frame, out, depth + 1);
                }
                return !broken_;
            });
        }
    }

    Line curve(const XmlElement& written, const Frame& outer, int depth) {
        const auto resolved = references_.resolved(written);
        if (!resolved || depth > kDeepest) {
            broken_ = true;
            return {};
        }
        const auto& element = *resolved;
        const auto frame = outer.within(element);
        constexpr auto kStraight = std::to_array<std::string_view>({"LineString", "LineStringSegment", "LinearRing", "GeodesicString", "Geodesic"});
        constexpr auto kUnread = std::to_array<std::string_view>({"ArcByCenterPoint", "ArcByBulge", "ArcStringByBulge", "BSpline", "Bezier", "CubicSpline", "Clothoid", "OffsetCurve"});
        if (isOneOf(element.name, kStraight)) {
            return positions(element, frame);
        }
        if (element.name == "Arc" || element.name == "ArcString") {
            return arcsThrough(positions(element, frame));
        }
        if (element.name == "Circle") {
            const auto given = positions(element, frame);
            const auto center = given.size() == 3 ? centerOf(given[0], given[1], given[2]) : std::nullopt;
            return center ? circle(given[0], *center) : fail();
        }
        if (element.name == "CircleByCenterPoint") {
            const auto center = positions(element, frame);
            const auto radius = radiusOf(element);
            return center.size() == 1 && radius ? circle(center[0] + Vec2{*radius, 0.0}, center[0]) : fail();
        }
        if (isOneOf(element.name, kUnread)) {
            return fail();
        }
        Line out;
        eachChild(element.inside, [&](const XmlElement& child) {
            if (!isSkipped(child.name)) {
                join(out, curve(child, frame, depth + 1));
            }
            return !broken_;
        });
        return out;
    }

    Line fail() noexcept {
        broken_ = true;
        return {};
    }

    static Line circle(const Vec2& from, const Vec2& center) {
        Line out{from};
        addArc(out, from, center + (center - from), from);
        return out;
    }

    Line arcsThrough(const Line& given) {
        if (given.size() < 3 || given.size() % 2 == 0) {
            return fail();
        }
        Line out{given.front()};
        for (std::size_t i = 2; i < given.size(); i += 2) {
            addArc(out, given[i - 2], given[i - 1], given[i]);
        }
        return out;
    }

    static std::optional<double> radiusOf(const XmlElement& circle) {
        std::optional<double> out;
        eachChild(circle.inside, [&](const XmlElement& child) {
            if (child.name == "radius") {
                const auto numbers = numbersIn(child.inside);
                constexpr double kLargest = 1e9;
                out = numbers.size() == 1 && numbers[0] > 0.0 && numbers[0] < kLargest ? std::optional{numbers[0]} : std::nullopt;
            }
            return !out;
        });
        return out;
    }

    /// Between spaces or commas; none when something else stands there.
    static std::vector<double> numbersIn(std::string_view text) {
        std::vector<double> out;
        constexpr std::string_view kBetween{" \t\r\n,"};
        for (auto at = text.find_first_not_of(kBetween); at != std::string_view::npos; at = text.find_first_not_of(kBetween, at)) {
            at += text[at] == '+' ? 1U : 0U;
            double value = 0.0;
            const auto read = std::from_chars(text.data() + at, text.data() + text.size(), value);
            const auto end = static_cast<std::size_t>(read.ptr - text.data());
            if (read.ec != std::errc{} || (end < text.size() && !kBetween.contains(text[end]))) {
                return {};
            }
            out.push_back(value);
            at = end;
        }
        return out;
    }

    /// In the order of the file, which may be that of an arc.
    Line positions(const XmlElement& element, const Frame& frame) {
        Line out;
        eachChild(element.inside, [&](const XmlElement& child) {
            const auto inner = frame.within(child);
            if (child.name == "pos") {
                add(out, numbersIn(child.inside), 0, inner);
            } else if (child.name == "posList") {
                add(out, numbersIn(child.inside), inner.numbers, inner);
            } else if (child.name == "coordinates") {
                const auto first = child.inside.substr(std::min(child.inside.find_first_not_of(" \t\r\n"), child.inside.size()));
                const auto tuple = first.substr(0, first.find_first_of(" \t\r\n"));
                add(out, numbersIn(child.inside), static_cast<std::size_t>(std::ranges::count(tuple, ',')) + 1, inner);
            } else if (child.name == "coord") {
                std::vector<double> numbers;
                eachChild(child.inside, [&](const XmlElement& axis) {
                    std::ranges::copy(numbersIn(axis.inside), std::back_inserter(numbers));
                    return true;
                });
                add(out, numbers, 0, inner);
            } else if (child.name == "pointProperty" || child.name == "pointRep") {
                auto property = references_.resolved(child).value_or(XmlElement{});
                const auto point = property.name == "Point" ? std::optional{property} : takeElement(property.inside);
                if (point && point->name == "Point") {
                    std::ranges::copy(positionsOfPoint(*point, inner), std::back_inserter(out));
                }
            }
            return !broken_;
        });
        return out;
    }

    /// Points within points are no part of GML, so this goes no deeper.
    Line positionsOfPoint(const XmlElement& point, const Frame& outer) {
        Line out;
        const auto frame = outer.within(point);
        eachChild(point.inside, [&](const XmlElement& child) {
            if (child.name == "pos" || child.name == "coordinates") {
                add(out, numbersIn(child.inside), 0, frame.within(child));
            }
            return !broken_;
        });
        return out;
    }

    /// `each`: how many numbers a point has; 0 when all are of one point.
    void add(Line& out, const std::vector<double>& numbers, std::size_t each, const Frame& frame) {
        const auto size = each == 0 ? numbers.size() : each;
        if (size < 2 || size > 4 || numbers.empty() || numbers.size() % size != 0 || !isInSystem(frame, {numbers[0], numbers[1]})) {
            broken_ = true;
            return;
        }
        out.reserve(out.size() + numbers.size() / size);
        for (std::size_t i = 0; i < numbers.size(); i += size) {
            const auto p = northFirst_ ? Vec2{numbers[i + 1], numbers[i]} : Vec2{numbers[i], numbers[i + 1]};
            if (!isOnMap(p)) {
                broken_ = true;
                return;
            }
            out.push_back(p);
        }
    }

    /// A layer has one system: that of its first object.
    bool isInSystem(const Frame& frame, const Vec2& first) {
        if (!system_) {
            system_ = frame.system;
            out_.system = systemNamed(frame.system);
            northFirst_ = isNorthFirst_(out_.system, isByStandard(frame.system), first);
        }
        return frame.system == *system_ || systemNamed(frame.system) == out_.system;
    }

    void lookForValues(std::string_view inside, const std::string& path, int depth) {
        eachChild(inside, [&](const XmlElement& child) {
            if (isSkipped(child.name) || isShape(child.name) || depth > kDeepest) {
                return true;
            }
            const auto here = path + '/' + std::string{child.name};
            auto within = child.inside;
            if (takeTag(within)) {
                lookForValues(child.inside, here, depth + 1);
            } else {
                setValue(here, valueOf(child));
            }
            return true;
        });
    }

    /// Of a link to something else its title, if it has one.
    std::string valueOf(const XmlElement& element) const {
        auto out = xmlText(element.inside, objects_.letters());
        for (const auto* const name : {"title", "href"}) {
            out = out.empty() ? xmlText(attribute(element, name), objects_.letters()) : out;
        }
        return out;
    }

    void setValue(const std::string& path, std::string value) {
        const auto [known, isNew] = places_.try_emplace(path, seen_.size());
        if (isNew) {
            constexpr std::size_t kLongestName = 200;
            const auto isTaken = [&](const std::string& name) { return std::ranges::contains(out_.fields, name, &model::DataField::name); };
            auto name = toUtf8(path.substr(path.rfind('/') + 1), objects_.letters());
            if (isTaken(name)) { // of another part of the object
                name = path.substr(1, path.find('/', 1) - 1) + '_' + name;
            }
            out_.fields.push_back({freeName(name, kLongestName, isTaken), model::DataKind::Text, {}});
            seen_.emplace_back();
            values_.resize(seen_.size());
        }
        if (value.empty()) {
            return;
        }
        auto& seen = seen_[known->second];
        auto& kept = values_[known->second];
        const bool flag = value == "true" || value == "false";
        seen.any = true;
        seen.flag = seen.flag && flag && kept.empty();
        seen.number = seen.number && kept.empty() && isPlainNumber(value);
        seen.date = seen.date && kept.empty() && isPlainDate(value);
        constexpr std::size_t kLongest = 4000;
        kept = kept.empty() ? std::move(value) : kept.size() < kLongest ? kept + ", " + value : std::move(kept);
        kept.resize(cutText(kept, kLongest).size());
    }

    Objects objects_;
    References references_;
    const NorthFirst& isNorthFirst_;
    const Area& area_;
    FeatureSet out_{};
    std::optional<std::string_view> system_{}; ///< as it is written
    std::map<std::string, std::size_t, std::less<>> places_{};
    std::vector<SeenValues> seen_{};
    std::vector<std::string> values_{}; ///< of the object that is being read
    std::size_t vertices_{0};
    bool northFirst_{false};
    bool broken_{false}; ///< a part of the shape cannot be read
};

/// The one a shape within names, or empty.
std::string_view systemWithin(std::string_view inside) noexcept {
    while (const auto tag = takeTag(inside)) {
        if (const auto name = attribute(*tag, "srsName"); !name.empty()) {
            return name;
        }
    }
    return {};
}

} // namespace

std::expected<std::vector<MapTable>, std::string> tablesOfGml(std::string_view text) {
    const Objects objects{text};
    if (auto trouble = objects.trouble(); !trouble.empty()) {
        return std::unexpected{std::move(trouble)};
    }
    std::vector<MapTable> out;
    std::set<std::string_view> known;
    objects.each([&](const XmlElement& object) {
        if (!known.contains(object.name) && Objects::hasShape(object.inside)) {
            known.insert(object.name);
            out.push_back({.name = std::string{object.name}});
        }
        return true;
    });
    return out;
}

std::expected<std::string, std::string> systemOfGml(std::string_view text, std::string_view kind) {
    const Objects objects{text};
    if (auto trouble = objects.trouble(); !trouble.empty()) {
        return std::unexpected{std::move(trouble)};
    }
    const auto wanted = objects.kindOr(kind);
    auto name = objects.frame().system;
    objects.each([&](const XmlElement& object) {
        const bool found = object.name == wanted && Objects::hasShape(object.inside);
        if (const auto told = found ? systemWithin(object.inside) : std::string_view{}; !told.empty()) {
            name = told;
        }
        return !found;
    });
    return systemNamed(name);
}

std::expected<FeatureSet, std::string> readGml(std::string_view text, std::string_view kind, const NorthFirst& isNorthFirst, const Area& area) {
    return Reader{text, isNorthFirst, area}.read(kind);
}

} // namespace pongocad::io::geo
