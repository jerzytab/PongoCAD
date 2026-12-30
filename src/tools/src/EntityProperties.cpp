#include <pongocad/tools/EntityProperties.hpp>
#include <pongocad/tools/Message.hpp>
#include <pongocad/core/commands/DataCommands.hpp>
#include <pongocad/core/commands/LineText.hpp>
#include <pongocad/tools/QuickSelect.hpp>

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/WidePolyline.hpp>
#include <pongocad/core/model/Annotations.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/Ucs.hpp>

#include <algorithm>
#include <charconv>
#include <array>
#include <cmath>
#include <format>
#include <functional>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace pongocad::tools {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

template <typename... Fs>
struct Overloaded : Fs... {
    using Fs::operator()...;
};

// --- Polyline measures (with bulges) ----------------------------------------

/// Enclosed area of a closed polyline: shoelace plus the circular segments.
double polylineArea(const geo::Polyline& poly) {
    double twice = 0.0;
    double segments = 0.0;
    const std::size_t n = poly.vertices.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& a = poly.vertices[i];
        const auto& b = poly.vertices[(i + 1) % n];
        twice += a.position.cross(b.position);
        if (const auto arc = geo::bulgeToArc(a.position, b.position, a.bulge)) {
            const double theta = std::abs(4.0 * std::atan(a.bulge));
            const double segment = 0.5 * arc->radius * arc->radius * (theta - std::sin(theta));
            segments += a.bulge > 0.0 ? segment : -segment;
        }
    }
    return std::abs(0.5 * twice + segments);
}

// --- Property definitions ---------------------------------------------------

/// A geometry property of one object type: how to read it and how to set it.
template <typename G>
struct GeometryProperty {
    const char* key;
    const char* label;
    PropertyKind kind;
    std::function<double(const G&)> get;
    /// Returns false when the value is not allowed. Empty: read-only.
    std::function<bool(G&, double)> set;
};

bool positive(double v) {
    return v > geo::kDefaultEps;
}

std::vector<GeometryProperty<geo::LineSegment>> lineProperties() {
    using L = geo::LineSegment;
    return {
        {"start.x", "Start X", PropertyKind::Number, [](const L& l) { return l.start.x; },
         [](L& l, double v) { l.start.x = v; return true; }},
        {"start.y", "Start Y", PropertyKind::Number, [](const L& l) { return l.start.y; },
         [](L& l, double v) { l.start.y = v; return true; }},
        {"end.x", "End X", PropertyKind::Number, [](const L& l) { return l.end.x; },
         [](L& l, double v) { l.end.x = v; return true; }},
        {"end.y", "End Y", PropertyKind::Number, [](const L& l) { return l.end.y; },
         [](L& l, double v) { l.end.y = v; return true; }},
        {"delta.x", "Delta X", PropertyKind::Number, [](const L& l) { return l.end.x - l.start.x; }, {}},
        {"delta.y", "Delta Y", PropertyKind::Number, [](const L& l) { return l.end.y - l.start.y; }, {}},
        {"length", "Length", PropertyKind::Number, [](const L& l) { return l.length(); },
         [](L& l, double v) {
             if (!positive(v) || l.length() <= geo::kDefaultEps) {
                 return false;
             }
             l.end = l.start + l.direction() * v;
             return true;
         }},
        {"angle", "Angle", PropertyKind::Angle,
         [](const L& l) { return (l.end - l.start).angle().normalizedTwoPi().degrees(); }, {}},
    };
}

std::vector<GeometryProperty<geo::Circle>> circleProperties() {
    using C = geo::Circle;
    return {
        {"center.x", "Center X", PropertyKind::Number, [](const C& c) { return c.center.x; },
         [](C& c, double v) { c.center.x = v; return true; }},
        {"center.y", "Center Y", PropertyKind::Number, [](const C& c) { return c.center.y; },
         [](C& c, double v) { c.center.y = v; return true; }},
        {"radius", "Radius", PropertyKind::Number, [](const C& c) { return c.radius; },
         [](C& c, double v) { c.radius = v; return positive(v); }},
        {"diameter", "Diameter", PropertyKind::Number, [](const C& c) { return 2.0 * c.radius; },
         [](C& c, double v) { c.radius = v / 2.0; return positive(v); }},
        {"circumference", "Circumference", PropertyKind::Number, [](const C& c) { return c.circumference(); },
         [](C& c, double v) { c.radius = v / geo::kTwoPi; return positive(v); }},
        {"area", "Area", PropertyKind::Factor, [](const C& c) { return c.area(); },
         [](C& c, double v) { c.radius = std::sqrt(std::max(v, 0.0) / geo::kPi); return positive(v); }},
    };
}

std::vector<GeometryProperty<geo::Arc>> arcProperties() {
    using A = geo::Arc;
    return {
        {"center.x", "Center X", PropertyKind::Number, [](const A& a) { return a.center.x; },
         [](A& a, double v) { a.center.x = v; return true; }},
        {"center.y", "Center Y", PropertyKind::Number, [](const A& a) { return a.center.y; },
         [](A& a, double v) { a.center.y = v; return true; }},
        {"radius", "Radius", PropertyKind::Number, [](const A& a) { return a.radius; },
         [](A& a, double v) { a.radius = v; return positive(v); }},
        {"startAngle", "Start angle", PropertyKind::Angle,
         [](const A& a) { return a.startAngle.normalizedTwoPi().degrees(); },
         [](A& a, double v) { a.startAngle = geo::Angle::fromDegrees(v); return true; }},
        {"endAngle", "End angle", PropertyKind::Angle,
         [](const A& a) { return a.endAngle.normalizedTwoPi().degrees(); },
         [](A& a, double v) { a.endAngle = geo::Angle::fromDegrees(v); return true; }},
        {"totalAngle", "Total angle", PropertyKind::Span, [](const A& a) { return a.sweepAngle().degrees(); }, {}},
        {"arcLength", "Arc length", PropertyKind::Number, [](const A& a) { return a.length(); }, {}},
    };
}

std::vector<GeometryProperty<geo::Polyline>> polylineProperties(bool closed) {
    using P = geo::Polyline;
    std::vector<GeometryProperty<P>> out{
        {"vertices", "Vertices", PropertyKind::Count,
         [](const P& p) { return static_cast<double>(p.vertices.size()); }, {}},
        {"length", "Length", PropertyKind::Number, [](const P& p) { return geo::lengthOf(p); }, {}},
        {"globalWidth", "Global width", PropertyKind::Number, [](const P& p) { return geo::commonWidth(p).value_or(0.0); },
         [](P& p, double v) { geo::setWidth(p, v); return v >= 0.0; }},
    };
    if (closed) {
        out.push_back({"area", "Area", PropertyKind::Factor, [](const P& p) { return polylineArea(p); }, {}});
    }
    return out;
}

std::vector<GeometryProperty<geo::Point>> pointProperties() {
    using P = geo::Point;
    return {
        {"position.x", "Position X", PropertyKind::Number, [](const P& p) { return p.position.x; },
         [](P& p, double v) { p.position.x = v; return true; }},
        {"position.y", "Position Y", PropertyKind::Number, [](const P& p) { return p.position.y; },
         [](P& p, double v) { p.position.y = v; return true; }},
    };
}

std::vector<GeometryProperty<geo::ConstructionLine>> constructionLineProperties() {
    using C = geo::ConstructionLine;
    return {
        {"base.x", "Base point X", PropertyKind::Number, [](const C& c) { return c.base.x; },
         [](C& c, double v) { c.base.x = v; return true; }},
        {"base.y", "Base point Y", PropertyKind::Number, [](const C& c) { return c.base.y; },
         [](C& c, double v) { c.base.y = v; return true; }},
        {"angle", "Angle", PropertyKind::Angle,
         [](const C& c) { return c.direction.angle().normalizedTwoPi().degrees(); },
         [](C& c, double v) { c.direction = geo::Vec2::fromPolar(1.0, geo::Angle::fromDegrees(v)); return true; }},
    };
}

std::vector<GeometryProperty<geo::Ellipse>> ellipseProperties() {
    using E = geo::Ellipse;
    return {
        {"center.x", "Center X", PropertyKind::Number, [](const E& e) { return e.center.x; },
         [](E& e, double v) { e.center.x = v; return true; }},
        {"center.y", "Center Y", PropertyKind::Number, [](const E& e) { return e.center.y; },
         [](E& e, double v) { e.center.y = v; return true; }},
        {"majorRadius", "Major radius", PropertyKind::Number, [](const E& e) { return e.majorRadius(); },
         [](E& e, double v) {
             if (!positive(v)) {
                 return false;
             }
             const double minor = e.minorRadius();
             e.majorAxis = e.majorAxis.normalized() * v;
             e.ratio = minor / v;
             e = e.normalized();
             return true;
         }},
        {"minorRadius", "Minor radius", PropertyKind::Number, [](const E& e) { return e.minorRadius(); },
         [](E& e, double v) {
             if (!positive(v)) {
                 return false;
             }
             e.ratio = v / e.majorRadius();
             e = e.normalized();
             return true;
         }},
        {"ratio", "Radius ratio", PropertyKind::Factor, [](const E& e) { return e.ratio; },
         [](E& e, double v) { e.ratio = v; return positive(v) && v <= 1.0; }},
        {"rotation", "Axis rotation", PropertyKind::Angle,
         [](const E& e) { return e.majorAxis.angle().normalizedTwoPi().degrees(); },
         [](E& e, double v) {
             e.majorAxis = geo::Vec2::fromPolar(e.majorRadius(), geo::Angle::fromDegrees(v));
             return true;
         }},
        {"area", "Full ellipse area", PropertyKind::Factor, [](const E& e) { return e.area(); }, {}},
    };
}

std::vector<GeometryProperty<geo::Text>> textProperties() {
    using T = geo::Text;
    return {
        {"height", "Height", PropertyKind::Number, [](const T& t) { return t.height; },
         [](T& t, double v) { t.height = v; return positive(v); }},
        {"rotation", "Rotation", PropertyKind::Angle,
         [](const T& t) { return t.rotation.normalizedTwoPi().degrees(); },
         [](T& t, double v) { t.rotation = geo::Angle::fromDegrees(v); return true; }},
        {"width_factor", "Width factor", PropertyKind::Factor, [](const T& t) { return t.shownWidthFactor(); },
         [](T& t, double v) { t.setWidthFactor(v); return positive(v); }},
        {"oblique", "Obliquing", PropertyKind::Span, [](const T& t) { return t.shownOblique().degrees(); },
         [](T& t, double v) {
             t.setOblique(geo::Angle::fromDegrees(v));
             return std::abs(v) <= geo::kMaxObliqueDegrees;
         }},
        {"column_width", "Frame width", PropertyKind::Number, [](const T& t) { return t.columnWidth; },
         [](T& t, double v) { t.columnWidth = v; return v >= 0.0; }},
        {"spacing", "Line spacing", PropertyKind::Factor, [](const T& t) { return t.spacingFactor; },
         [](T& t, double v) { t.spacingFactor = v; return v >= 0.25 && v <= 4.0; }},
        {"position.x", "Position X", PropertyKind::Number, [](const T& t) { return t.position.x; },
         [](T& t, double v) { t.position.x = v; return true; }},
        {"position.y", "Position Y", PropertyKind::Number, [](const T& t) { return t.position.y; },
         [](T& t, double v) { t.position.y = v; return true; }},
    };
}

std::vector<GeometryProperty<geo::Leader>> leaderProperties() {
    using L = geo::Leader;
    return {
        {"rotation", "Text rotation", PropertyKind::Angle,
         [](const L& l) { return l.rotation.normalizedTwoPi().degrees(); },
         [](L& l, double v) { l.rotation = geo::Angle::fromDegrees(v); return true; }},
        {"tip.x", "Arrow X", PropertyKind::Number, [](const L& l) { return l.points.front().x; },
         [](L& l, double v) { l.points.front().x = v; return true; }},
        {"tip.y", "Arrow Y", PropertyKind::Number, [](const L& l) { return l.points.front().y; },
         [](L& l, double v) { l.points.front().y = v; return true; }},
    };
}

std::vector<GeometryProperty<model::Multiline>> multilineProperties() {
    using M = model::Multiline;
    return {
        {"scale", "Scale", PropertyKind::Factor, [](const M& m) { return m.scale; },
         [](M& m, double v) { m.scale = v; return !geo::isZero(v); }},
    };
}

std::vector<GeometryProperty<geo::Dimension>> dimensionProperties(const geo::Dimension& shown) {
    if (shown.kind == geo::DimensionKind::Angular) {
        return {};
    }
    return {
        {"viewFactor", "Measurement factor", PropertyKind::Number, [](const geo::Dimension& d) { return d.viewFactor; },
         [](geo::Dimension& d, double v) { d.viewFactor = v; return positive(v); }},
    };
}

std::vector<GeometryProperty<geo::Table>> tableProperties() {
    using T = geo::Table;
    return {
        {"height", "Text height", PropertyKind::Number, [](const T& t) { return t.textHeight(); },
         [](T& t, double v) { t.scale = v / t.style.dataHeight; return positive(v); }},
        {"rotation", "Rotation", PropertyKind::Angle,
         [](const T& t) { return t.rotation.normalizedTwoPi().degrees(); },
         [](T& t, double v) { t.rotation = geo::Angle::fromDegrees(v); return true; }},
        {"position.x", "Position X", PropertyKind::Number, [](const T& t) { return t.position.x; },
         [](T& t, double v) { t.position.x = v; return true; }},
        {"position.y", "Position Y", PropertyKind::Number, [](const T& t) { return t.position.y; },
         [](T& t, double v) { t.position.y = v; return true; }},
        {"columns", "Columns", PropertyKind::Count, [](const T& t) { return static_cast<double>(t.columns.size()); }, {}},
        {"rows", "Rows", PropertyKind::Count, [](const T& t) { return static_cast<double>(t.rows.size()); }, {}},
        {"width", "Width", PropertyKind::Number, [](const T& t) { return t.width(); }, {}},
    };
}

std::vector<GeometryProperty<geo::Spline>> splineProperties() {
    using S = geo::Spline;
    return {
        {"length", "Length", PropertyKind::Number, [](const S& s) { return s.length(); }, {}},
        {"area", "Area", PropertyKind::Factor, [](const S& s) { return s.area(); }, {}},
    };
}

/// Or a computed value next to nothing would read "-0.0000".
bool isShownAsZero(double value) {
    return std::abs(value) < 5e-5;
}

std::vector<GeometryProperty<geo::Region>> regionProperties() {
    using R = geo::Region;
    return {
        {"area", "Area", PropertyKind::Factor, [](const R& r) { return r.area(); }, {}},
        {"perimeter", "Circumference", PropertyKind::Number, [](const R& r) { return r.perimeter(); }, {}},
        {"loops", "Outlines", PropertyKind::Count, [](const R& r) { return static_cast<double>(r.loops.size()); }, {}},
        {"centroid.x", "Centroid X", PropertyKind::Number, [](const R& r) { return isShownAsZero(r.centroid().x) ? 0.0 : r.centroid().x; }, {}},
        {"centroid.y", "Centroid Y", PropertyKind::Number, [](const R& r) { return isShownAsZero(r.centroid().y) ? 0.0 : r.centroid().y; }, {}},
    };
}

std::string shownPattern(const geo::Hatch& hatch) {
    return hatch.gradient ? "GRADIENT" : hatch.pattern.name;
}

std::vector<GeometryProperty<geo::Hatch>> hatchProperties() {
    using H = geo::Hatch;
    return {
        {"scale", "Pattern scale", PropertyKind::Factor, [](const H& h) { return h.scale; },
         [](H& h, double v) { h.scale = v; return positive(v); }},
        {"rotation", "Angle", PropertyKind::Angle,
         [](const H& h) { return h.rotation.normalizedTwoPi().degrees(); },
         [](H& h, double v) { h.rotation = geo::Angle::fromDegrees(v); return true; }},
        {"area", "Area", PropertyKind::Factor, [](const H& h) { return h.area(); }, {}},
    };
}

std::vector<GeometryProperty<model::Insert>> insertProperties() {
    using I = model::Insert;
    const auto allowed = [](double v) { return std::abs(v) > geo::kDefaultEps; };
    return {
        {"position.x", "Position X", PropertyKind::Number, [](const I& i) { return i.position.x; },
         [](I& i, double v) { i.position.x = v; return true; }},
        {"position.y", "Position Y", PropertyKind::Number, [](const I& i) { return i.position.y; },
         [](I& i, double v) { i.position.y = v; return true; }},
        {"scale.x", "Scale X", PropertyKind::Factor, [](const I& i) { return i.scaleX; },
         [allowed](I& i, double v) {
             i.scaleX = v;
             if (i.block && i.block->traits.uniformScale) {
                 i.scaleY = std::copysign(v, i.scaleY);
             }
             return allowed(v);
         }},
        {"scale.y", "Scale Y", PropertyKind::Factor, [](const I& i) { return i.scaleY; },
         [allowed](I& i, double v) {
             i.scaleY = v;
             if (i.block && i.block->traits.uniformScale) {
                 i.scaleX = std::copysign(v, i.scaleX);
             }
             return allowed(v);
         }},
        {"rotation", "Rotation", PropertyKind::Turn,
         [](const I& i) { return i.rotation.normalizedTwoPi().degrees(); },
         [](I& i, double v) { i.rotation = geo::Angle::fromDegrees(v); return true; }},
    };
}

std::vector<GeometryProperty<model::RasterImage>> imageProperties() {
    using I = model::RasterImage;
    // The picture keeps its proportions, as in AutoCAD.
    const auto resize = [](I& i, double factor) {
        if (!positive(factor)) {
            return false;
        }
        i.u = i.u * factor;
        i.v = i.v * factor;
        return true;
    };
    const auto share = [](int I::*field) {
        return [field](I& i, double v) {
            i.*field = static_cast<int>(std::lround(std::clamp(v, 0.0, 100.0)));
            return v >= 0.0 && v <= 100.0;
        };
    };
    return {
        {"position.x", "Position X", PropertyKind::Number, [](const I& i) { return i.position.x; },
         [](I& i, double v) { i.position.x = v; return true; }},
        {"position.y", "Position Y", PropertyKind::Number, [](const I& i) { return i.position.y; },
         [](I& i, double v) { i.position.y = v; return true; }},
        {"width", "Width", PropertyKind::Number, [](const I& i) { return i.width(); },
         [resize](I& i, double v) { return resize(i, v / i.width()); }},
        {"height", "Height", PropertyKind::Number, [](const I& i) { return i.height(); },
         [resize](I& i, double v) { return resize(i, v / i.height()); }},
        {"rotation", "Rotation", PropertyKind::Turn, [](const I& i) { return i.rotation().degrees(); },
         [](I& i, double v) {
             const auto turn = geo::Angle::fromDegrees(v) - i.rotation();
             i.u = i.u.rotated(turn);
             i.v = i.v.rotated(turn);
             return true;
         }},
        {"brightness", "Brightness (0-100)", PropertyKind::Factor, [](const I& i) { return static_cast<double>(i.brightness); },
         share(&I::brightness)},
        {"contrast", "Contrast (0-100)", PropertyKind::Factor, [](const I& i) { return static_cast<double>(i.contrast); },
         share(&I::contrast)},
        {"fade", "Fade (0-100)", PropertyKind::Factor, [](const I& i) { return static_cast<double>(i.fade); }, share(&I::fade)},
    };
}

std::vector<GeometryProperty<model::SheetView>> sheetViewProperties() {
    using V = model::SheetView;
    return {
        {"center.x", "Center X", PropertyKind::Number, [](const V& v) { return v.center.x; },
         [](V& v, double x) { v.center.x = x; return true; }},
        {"center.y", "Center Y", PropertyKind::Number, [](const V& v) { return v.center.y; },
         [](V& v, double y) { v.center.y = y; return true; }},
        {"width", "Width", PropertyKind::Number, [](const V& v) { return v.width; },
         [](V& v, double w) { if (positive(w)) { v.resize(w, v.height); } return positive(w); }},
        {"height", "Height", PropertyKind::Number, [](const V& v) { return v.height; },
         [](V& v, double h) { if (positive(h)) { v.resize(v.width, h); } return positive(h); }},
        {"view.x", "View center X", PropertyKind::Number, [](const V& v) { return v.viewCenter.x; },
         [](V& v, double x) { v.viewCenter.x = x; return true; }},
        {"view.y", "View center Y", PropertyKind::Number, [](const V& v) { return v.viewCenter.y; },
         [](V& v, double y) { v.viewCenter.y = y; return true; }},
    };
}

std::string replaceAll(std::string text, std::string_view from, std::string_view to) {
    for (std::size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size()) {
        text.replace(at, from.size(), to);
    }
    return text;
}

std::string_view dimensionName(geo::DimensionKind kind) noexcept {
    switch (kind) {
        case geo::DimensionKind::Linear: return "Linear dimension";
        case geo::DimensionKind::Aligned: return "Aligned dimension";
        case geo::DimensionKind::Radius: return "Radius dimension";
        case geo::DimensionKind::Diameter: return "Diameter dimension";
        case geo::DimensionKind::Angular: return "Angular dimension";
        case geo::DimensionKind::ArcLength: return "Arc length dimension";
        case geo::DimensionKind::Ordinate: return "Ordinate dimension";
        case geo::DimensionKind::JoggedRadius: return "Jogged radius dimension";
    }
    return "Dimension";
}

const std::string& textStyleNameOf(const model::EntityGeometry& geometry) {
    return std::get<geo::Text>(geometry).style.name;
}

/// The text a property edits: "\P" for line breaks, "<>" for a measured value.
std::string contentOf(const model::Entity& entity) {
    if (const auto* d = std::get_if<geo::Dimension>(&entity.geometry)) {
        return d->text.empty() ? "<>" : replaceAll(d->text, "\n", "\\P");
    }
    if (const auto* leader = std::get_if<geo::Leader>(&entity.geometry)) {
        return replaceAll(leader->text, "\n", "\\P");
    }
    return replaceAll(std::get<geo::Text>(entity.geometry).content, "\n", "\\P");
}

// --- Gathering --------------------------------------------------------------

/// Is it drawn with its linetype?
bool takesLineText(const model::EntityGeometry& geometry) {
    return std::visit([]<typename T>(const T&) {
        return std::is_same_v<T, geo::LineSegment> || std::is_same_v<T, geo::Circle> || std::is_same_v<T, geo::Arc>
            || std::is_same_v<T, geo::Ellipse> || std::is_same_v<T, geo::Spline> || std::is_same_v<T, geo::Polyline>
            || std::is_same_v<T, geo::ConstructionLine> || std::is_same_v<T, geo::Region>;
    }, geometry);
}

std::vector<const model::Entity*> entitiesOf(const model::Document& doc, std::span<const model::EntityId> ids) {
    std::vector<const model::Entity*> out;
    for (const auto id : ids) {
        if (const auto* entity = doc.findEntity(id)) {
            out.push_back(entity);
        }
    }
    return out;
}

/// The common value, or nullopt when the objects differ.
template <typename T, typename Get, typename Same>
std::optional<T> common(const std::vector<const model::Entity*>& entities, Get get, Same same) {
    std::optional<T> value;
    for (const auto* entity : entities) {
        const T current = get(*entity);
        if (!value) {
            value = current;
        } else if (!same(*value, current)) {
            return std::nullopt;
        }
    }
    return value;
}

bool sameNumber(double a, double b) {
    return geo::isClose(a, b, 1e-9);
}

/// A coordinate, which the UCS changes. Directions are kept in the world and
/// change only when shown.
bool isCoordinate(std::string_view key) {
    return (key.ends_with(".x") || key.ends_with(".y")) && !key.starts_with("scale.");
}

model::EntityGeometry inUcs(const model::EntityGeometry& geometry, const model::Ucs& ucs) {
    return model::rotateGeometry(model::translateGeometry(geometry, -ucs.origin), {}, -ucs.angle);
}

model::EntityGeometry outOfUcs(const model::EntityGeometry& geometry, const model::Ucs& ucs) {
    return model::translateGeometry(model::rotateGeometry(geometry, {}, ucs.angle), ucs.origin);
}

template <typename G>
void appendGeometryRows(
    PropertySheet& sheet,
    const std::vector<const model::Entity*>& entities,
    const model::Ucs& ucs,
    const std::vector<GeometryProperty<G>>& properties
) {
    for (const auto& property : properties) {
        const bool turned = isCoordinate(property.key) && !ucs.isWorld();
        const auto read = [&](const model::Entity& e) {
            if (!turned) {
                return property.get(std::get<G>(e.geometry));
            }
            const double value = property.get(std::get<G>(inUcs(e.geometry, ucs)));
            return std::abs(value) < 1e-9 ? 0.0 : value; // never "-0.0000"
        };
        const auto value = common<double>(entities, read, sameNumber);
        PropertyRow row{property.key, "Geometry", property.label, property.kind, std::nullopt, !property.set};
        if (value) {
            row.value = *value;
        }
        sheet.rows.push_back(std::move(row));
    }
}

/// Edits one geometry property of every object of type G; nullopt if not allowed.
template <typename G>
std::optional<std::vector<model::Entity>> editGeometry(
    const std::vector<const model::Entity*>& entities,
    const model::Ucs& ucs,
    const std::vector<GeometryProperty<G>>& properties,
    std::string_view key,
    double value
) {
    const auto it = std::ranges::find_if(properties, [&](const auto& p) { return key == p.key; });
    if (it == properties.end() || !it->set) {
        return std::nullopt;
    }
    std::vector<model::Entity> after;
    for (const auto* entity : entities) {
        auto updated = *entity;
        const bool turned = isCoordinate(key) && !ucs.isWorld();
        if (turned) {
            updated.geometry = inUcs(updated.geometry, ucs);
        }
        if (!it->set(std::get<G>(updated.geometry), value)) {
            return std::nullopt;
        }
        if (turned) {
            updated.geometry = outOfUcs(updated.geometry, ucs);
        }
        after.push_back(std::move(updated));
    }
    return after;
}

constexpr std::string_view kAttributeKey = "attribute:"; ///< followed by the tag

// Followed by the name of a parameter or of a list of sizes.
constexpr std::string_view kParameterKey = "parameter:";
constexpr std::string_view kAlongYKey = "parameter_y:"; ///< the other coordinate of a displacement
constexpr std::string_view kChoiceKey = "choice:";
constexpr std::string_view kTextKey = "choicetext:";
constexpr std::string_view kLookKey = "look:"; ///< followed by the name of the list of looks

const model::BlockDefinition& blockOf(const model::Entity& entity) {
    return *std::get<model::Insert>(entity.geometry).block;
}

/// The place of the parameter of that name in the block of an insert.
std::optional<std::size_t> parameterAt(const model::Entity& entity, std::string_view name) {
    const auto& all = blockOf(entity).traits.behavior.parameters;
    const auto it = std::ranges::find(all, name, &model::BlockParameter::name);
    return it != all.end() ? std::optional{static_cast<std::size_t>(it - all.begin())} : std::nullopt;
}

const model::BlockChoice* choiceAt(const model::Entity& entity, std::string_view name) {
    const auto& all = blockOf(entity).traits.behavior.choices;
    const auto it = std::ranges::find(all, name, &model::BlockChoice::name);
    return it != all.end() ? &*it : nullptr;
}

/// Rows for what inserts of a dynamic block have of their own, as far as all
/// `entities` have it.
/// Whether the formula is a size that never changes. Blocks of AutoCAD have
/// many of them, and there is nothing to choose in an insert.
bool isPlainNumber(const std::string& formula) {
    double value = 0.0;
    const auto* end = formula.data() + formula.size();
    const auto [stop, error] = std::from_chars(formula.data(), end, value);
    return error == std::errc{} && stop == end;
}

std::vector<PropertyRow> parameterRows(const std::vector<const model::Entity*>& entities) {
    std::vector<PropertyRow> out;
    const auto& behavior = blockOf(*entities.front()).traits.behavior;
    if (const auto& looks = behavior.looks;
        !looks.empty() && std::ranges::all_of(entities, [&](const auto* e) { return blockOf(*e).traits.behavior.looks == looks; })) {
        PropertyRow row{std::string{kLookKey} + looks.name, "Block parameters", looks.name, PropertyKind::Choice, std::nullopt, false};
        std::ranges::transform(looks.all, std::back_inserter(row.options), &model::BlockLooks::Look::name);
        const auto shown = [&](const model::Entity& e) { return looks.all[blockOf(e).look].name; };
        if (const auto shared = common<std::string>(entities, shown, std::equal_to<>{})) {
            row.value = *shared;
        }
        out.push_back(std::move(row));
    }
    for (const auto& choice : behavior.choices) {
        const auto same = [&](const auto* e) {
            const auto* its = choiceAt(*e, choice.name);
            return its != nullptr && *its == choice && (its->offIn & model::lookBit(blockOf(*e))) == 0;
        };
        if (!std::ranges::all_of(entities, same)) {
            continue;
        }
        PropertyRow row{std::string{kChoiceKey} + choice.name, "Block parameters", choice.name, PropertyKind::Choice, std::nullopt, false};
        for (const auto& line : choice.rows) {
            row.options.push_back(line.name);
        }
        const auto chosen = [&](const model::Entity& e) {
            const auto at = model::chosenRow(blockOf(e), choice);
            return at ? choice.rows[*at].name : std::string{};
        };
        if (const auto shared = common<std::string>(entities, chosen, std::equal_to<>{})) {
            row.value = *shared;
        }
        out.push_back(std::move(row));
        for (std::size_t i = 0; i < choice.texts.size(); ++i) {
            PropertyRow told{std::string{kTextKey} + choice.texts[i], "Block parameters", choice.texts[i], PropertyKind::Text, std::nullopt, true};
            const auto text = [&](const model::Entity& e) {
                const auto at = model::chosenRow(blockOf(e), choice);
                return at ? choice.rows[*at].texts[i] : std::string{};
            };
            if (const auto shared = common<std::string>(entities, text, std::equal_to<>{})) {
                told.value = *shared;
            }
            out.push_back(std::move(told));
        }
    }
    for (const auto& parameter : behavior.parameters) {
        const auto same = [&](const auto* e) {
            const auto at = parameterAt(*e, parameter.name);
            if (!at) {
                return false;
            }
            const auto& its = blockOf(*e).traits.behavior.parameters[*at];
            return its.kind == parameter.kind && (its.offIn & model::lookBit(blockOf(*e))) == 0 && !isPlainNumber(its.formula);
        };
        if (!std::ranges::all_of(entities, same)) {
            continue;
        }
        const auto counted = [&](const auto* e) {
            return !blockOf(*e).traits.behavior.parameters[*parameterAt(*e, parameter.name)].formula.empty();
        };
        const auto add = [&](std::string_view key, std::string label, PropertyKind kind, double model::BlockValue::* part) {
            PropertyRow row{std::string{key} + parameter.name, "Block parameters", std::move(label), kind, std::nullopt, std::ranges::any_of(entities, counted)};
            const auto value = [&](const model::Entity& e) {
                const double own = model::parameterValue(blockOf(e), *parameterAt(e, parameter.name)).*part;
                return kind == PropertyKind::Span ? geo::Angle::fromRadians(own).degrees() : own;
            };
            if (const auto shared = common<double>(entities, value, sameNumber)) {
                if (kind == PropertyKind::Flag) {
                    row.value = *shared != 0.0;
                } else {
                    row.value = *shared;
                }
            }
            out.push_back(std::move(row));
        };
        switch (parameter.kind) {
            case model::BlockParameterKind::Length:
                add(kParameterKey, parameter.name, PropertyKind::Number, &model::BlockValue::x);
                break;
            case model::BlockParameterKind::Turn: add(kParameterKey, parameter.name, PropertyKind::Span, &model::BlockValue::x); break;
            case model::BlockParameterKind::Flip: add(kParameterKey, parameter.name, PropertyKind::Flag, &model::BlockValue::x); break;
            case model::BlockParameterKind::Place:
                add(kParameterKey, parameter.name + " X", PropertyKind::Number, &model::BlockValue::x);
                add(kAlongYKey, parameter.name + " Y", PropertyKind::Number, &model::BlockValue::y);
                break;
        }
    }
    return out;
}

/// The block of an insert after one of parameterRows() was changed; nullptr
/// when it cannot be.
model::BlockPtr withParameter(const model::Entity& entity, std::string_view key, const PropertyValue& value) {
    const auto* insert = std::get_if<model::Insert>(&entity.geometry);
    if (insert == nullptr || !insert->block) {
        return nullptr;
    }
    if (key.starts_with(kLookKey)) {
        const auto& all = insert->block->traits.behavior.looks.all;
        const auto* typed = std::get_if<std::string>(&value);
        const auto look = typed != nullptr ? std::ranges::find(all, *typed, &model::BlockLooks::Look::name) : all.end();
        return look != all.end() ? model::withLook(insert->block, static_cast<std::size_t>(look - all.begin())) : nullptr;
    }
    if (key.starts_with(kChoiceKey)) {
        const auto* choice = choiceAt(entity, key.substr(kChoiceKey.size()));
        const auto* typed = std::get_if<std::string>(&value);
        if (choice == nullptr || typed == nullptr) {
            return nullptr;
        }
        const auto row = std::ranges::find(choice->rows, *typed, &model::BlockChoice::Row::name);
        return row != choice->rows.end() ? model::withRow(insert->block, *choice, static_cast<std::size_t>(row - choice->rows.begin()))
                                         : nullptr;
    }
    const bool alongY = key.starts_with(kAlongYKey);
    const auto at = parameterAt(entity, key.substr(alongY ? kAlongYKey.size() : kParameterKey.size()));
    if (!at) {
        return nullptr;
    }
    auto values = model::parameterValues(*insert->block);
    if (!insert->block->traits.behavior.parameters[*at].formula.empty()) {
        return nullptr;
    }
    const auto kind = insert->block->traits.behavior.parameters[*at].kind;
    if (const auto* flag = std::get_if<bool>(&value); flag != nullptr && kind == model::BlockParameterKind::Flip) {
        values[*at].x = *flag ? 1.0 : 0.0;
        return model::withValues(insert->block, std::move(values));
    }
    const auto* number = std::get_if<double>(&value);
    if (number == nullptr || !std::isfinite(*number) || kind == model::BlockParameterKind::Flip
        || (kind == model::BlockParameterKind::Length && *number <= geo::kDefaultEps)) {
        return nullptr;
    }
    (alongY ? values[*at].y : values[*at].x) =
        kind == model::BlockParameterKind::Turn ? geo::Angle::fromDegrees(*number).radians() : *number;
    return model::withValues(insert->block, std::move(values));
}

/// The attribute rows of a definition, by key; nullptr for other keys.
std::string geo::AttributeDefinition::* definitionField(std::string_view key) noexcept {
    return key == "attribute_prompt"    ? &geo::AttributeDefinition::prompt
        : key == "attribute_default" ? &geo::AttributeDefinition::defaultValue
                                      : nullptr;
}

bool isDefinition(const model::Entity& entity) {
    const auto* text = std::get_if<geo::Text>(&entity.geometry);
    return text != nullptr && text->attribute.has_value();
}

/// The value `entity`, an insert, shows for `tag`; nullptr if its block has
/// no such attribute.
const std::string* valueOf(const model::Entity& entity, std::string_view tag) {
    const auto& insert = std::get<model::Insert>(entity.geometry);
    for (const auto* definition : model::attributesOf(*insert.block)) {
        if (definition->content == tag) {
            return &model::attributeValue(insert, *definition);
        }
    }
    return nullptr;
}

/// Copies of the entities with `change` applied to each.
std::vector<model::Entity> withEach(
    std::span<const model::Entity* const> entities,
    const std::function<void(model::Entity&)>& change
) {
    std::vector<model::Entity> after;
    after.reserve(entities.size());
    for (const auto* e : entities) {
        after.push_back(*e);
        change(after.back());
    }
    return after;
}

constexpr std::string_view kDataKey = "data:"; ///< followed by the names of the set and of the field
constexpr char kBetweenNames = '\x1f'; // names cannot have it

bool hasDataSet(const model::Entity& entity, std::string_view name) {
    return entity.data && entity.data->sets.contains(name);
}

/// Of the sets that all the objects have.
void appendDataRows(PropertySheet& sheet, const model::Document& document, const std::vector<const model::Entity*>& entities) {
    for (const auto& set : document.dataSets()) {
        if (!std::ranges::all_of(entities, [&](const auto* e) { return hasDataSet(*e, set.name); })) {
            continue;
        }
        for (const auto& field : set.fields) {
            PropertyRow row{std::string{kDataKey} + set.name + kBetweenNames + field.name, set.name, field.name, PropertyKind::Content, std::nullopt};
            auto value = common<std::string>(
                entities, [&](const model::Entity& e) { return std::string{e.data->value(set.name, field.name)}; }, std::equal_to<>{}
            );
            if (field.kind == model::DataKind::Flag) {
                // One that is not filled in says no.
                if (const auto on = common<bool>(
                        entities, [&](const model::Entity& e) { return e.data->value(set.name, field.name) == model::kDataYes; }, std::equal_to<>{}
                    )) {
                    row.value = *on;
                }
                row.kind = PropertyKind::Flag;
                sheet.rows.push_back(std::move(row));
                continue;
            }
            if (field.kind == model::DataKind::Choice) {
                row.kind = PropertyKind::Choice;
                row.options = {std::string{}};
                row.options.insert(row.options.end(), field.options.begin(), field.options.end());
                if (value && !std::ranges::contains(row.options, *value)) { // came with another drawing
                    row.options.push_back(*value);
                }
            } else if (field.kind == model::DataKind::Date) {
                row.kind = PropertyKind::Date;
            }
            if (value) {
                row.value = *std::move(value);
            }
            sheet.rows.push_back(std::move(row));
        }
    }
}

std::unique_ptr<core::commands::Command> makeDataChange(
    const model::Document& document, std::span<const model::EntityId> selection, std::string_view key, const PropertyValue& value
) {
    const auto* text = std::get_if<std::string>(&value);
    if (key == kAddDataSetKey || key == kRemoveDataSetKey) {
        if (text == nullptr || model::findDataSet(document.dataSets(), *text) == nullptr) {
            return nullptr;
        }
        return core::commands::changeObjectData(document, selection, [&](model::ObjectData& data) {
            if (key == kAddDataSetKey) {
                data.sets.try_emplace(*text);
            } else {
                data.sets.erase(*text);
            }
        });
    }
    key.remove_prefix(kDataKey.size());
    const auto between = key.find(kBetweenNames);
    if (between == std::string_view::npos) {
        return nullptr;
    }
    const std::string setName{key.substr(0, between)};
    const std::string fieldName{key.substr(between + 1)};
    const auto* set = model::findDataSet(document.dataSets(), setName);
    const auto* field = set != nullptr ? set->find(fieldName) : nullptr;
    const auto* flag = std::get_if<bool>(&value);
    if (field == nullptr || (text == nullptr && flag == nullptr)) {
        return nullptr;
    }
    const auto kept = model::dataValueFrom(*field, text != nullptr ? std::string_view{*text} : *flag ? model::kDataYes : model::kDataNo);
    if (!kept) {
        return nullptr;
    }
    return core::commands::changeObjectData(document, selection, [&](model::ObjectData& data) {
        const auto its = data.sets.find(setName);
        if (its == data.sets.end()) {
            return;
        }
        if (kept->empty()) {
            its->second.erase(fieldName);
        } else {
            its->second.insert_or_assign(fieldName, *kept);
        }
    });
}

/// Rows of hatches that are all gradients.
void appendGradientRows(PropertySheet& sheet, const std::vector<const model::Entity*>& entities) {
    const auto add = [&]<typename T>(std::string key, std::string label, PropertyKind kind, T (*get)(const geo::HatchGradient&)) {
        PropertyRow row{std::move(key), "Gradient", std::move(label), kind, std::nullopt, false};
        if (const auto value = common<T>(
                entities, [get](const model::Entity& e) { return get(*std::get<geo::Hatch>(e.geometry).gradient); },
                std::equal_to<>{}
            )) {
            row.value = *value;
        }
        sheet.rows.push_back(std::move(row));
    };
    add("gradient_shape", "Shape", PropertyKind::GradientShape, +[](const geo::HatchGradient& g) {
        return std::string{gradientShapeNames()[static_cast<std::size_t>(g.shape)]};
    });
    add("gradient_first", "Color 1", PropertyKind::CustomColor, +[](const geo::HatchGradient& g) {
        return model::ColorRgb{g.first.r, g.first.g, g.first.b};
    });
    add("gradient_second", "Color 2", PropertyKind::CustomColor, +[](const geo::HatchGradient& g) {
        return model::ColorRgb{g.second.r, g.second.g, g.second.b};
    });
    add("gradient_centered", "Centered", PropertyKind::Flag, +[](const geo::HatchGradient& g) { return g.centered; });
}

/// Changes one value of a gradient; false when it is not a value for `key`.
bool changeGradient(geo::HatchGradient& gradient, std::string_view key, const PropertyValue& value) {
    if (key == "gradient_shape") {
        const auto* name = std::get_if<std::string>(&value);
        const auto names = gradientShapeNames();
        const auto found = name != nullptr ? std::ranges::find(names, *name) : names.end();
        if (found == names.end()) {
            return false;
        }
        gradient.shape = static_cast<geo::GradientShape>(found - names.begin());
        return true;
    }
    if (key == "gradient_centered") {
        const auto* flag = std::get_if<bool>(&value);
        gradient.centered = flag != nullptr ? *flag : gradient.centered;
        return flag != nullptr;
    }
    const auto* color = std::get_if<model::ColorRgb>(&value);
    if (color == nullptr || color->byLayer || color->byBlock || (key != "gradient_first" && key != "gradient_second")) {
        return false;
    }
    (key == "gradient_first" ? gradient.first : gradient.second) = {color->r, color->g, color->b};
    return true;
}

/// Does the object follow what it is on?
PropertyRow linkedRow(const std::vector<const model::Entity*>& entities, const char* group) {
    PropertyRow row{"linked", group, "Associative", PropertyKind::Flag, std::nullopt, false};
    if (const auto linked = common<bool>(
            entities, [](const model::Entity& e) { return e.links && e.links->holds(); }, std::equal_to<>{}
        )) {
        row.value = *linked;
    }
    return row;
}

} // namespace

std::string_view entityTypeName(const model::EntityGeometry& geometry) noexcept {
    return std::visit(
        Overloaded{
            [](const geo::LineSegment&) { return std::string_view{"Line"}; },
            [](const geo::Circle&) { return std::string_view{"Circle"}; },
            [](const geo::Arc&) { return std::string_view{"Arc"}; },
            [](const geo::Polyline&) { return std::string_view{"Polyline"}; },
            [](const geo::Point&) { return std::string_view{"Point"}; },
            [](const geo::Ellipse& e) { return std::string_view{e.isFull() ? "Ellipse" : "Elliptical Arc"}; },
            [](const geo::Text& t) { return std::string_view{t.attribute ? "Block attribute" : "Text"}; },
            [](const geo::Dimension& d) { return dimensionName(d.kind); },
            [](const geo::Table&) { return std::string_view{"Table"}; },
            [](const geo::Leader&) { return std::string_view{"Leader"}; },
            [](const model::Multiline&) { return std::string_view{"Multiline"}; },
            [](const geo::Hatch& h) { return std::string_view{h.cover ? "Wipeout" : h.gradient ? "Gradient" : "Hatch"}; },
            [](const geo::Region&) { return std::string_view{"Region"}; },
            [](const geo::ConstructionLine& c) { return std::string_view{c.ray ? "Ray" : "Construction line"}; },
            [](const geo::Spline&) { return std::string_view{"Spline"}; },
            [](const model::Insert&) { return std::string_view{"Block reference"}; },
            [](const model::SheetView&) { return std::string_view{"Viewport"}; },
            [](const model::RasterImage& i) { return std::string_view{i.page > 0 ? "PDF underlay" : "Image"}; },
        },
        geometry
    );
}

std::span<const std::string_view> gradientShapeNames() noexcept {
    static constexpr auto names = std::to_array<std::string_view>(
        {"Linear", "Cylindrical", "Spherical", "Hemispherical", "Curved"}
    );
    return names;
}

bool takesTextStyle(const model::EntityGeometry& geometry) noexcept {
    return std::holds_alternative<geo::Text>(geometry);
}

bool takesTableStyle(const model::EntityGeometry& geometry) noexcept {
    return std::holds_alternative<geo::Table>(geometry);
}

bool takesDimensionStyle(const model::EntityGeometry& geometry) noexcept {
    return std::holds_alternative<geo::Dimension>(geometry);
}

bool takesLeaderStyle(const model::EntityGeometry& geometry) noexcept {
    return std::holds_alternative<geo::Leader>(geometry);
}


namespace {

double paperHeight(const geo::Text& text) {
    return text.height / text.annotation.unitsPerMm();
}

/// "1:50; 1:100"
std::string scalesText(const geo::Annotation& annotation) {
    std::string out;
    for (const double scale : annotation.scales) {
        out += (out.empty() ? "" : "; ") + model::scaleText(scale);
    }
    return out;
}

std::optional<std::vector<double>> scalesFrom(std::string_view text) {
    std::vector<double> out;
    while (!text.empty()) {
        const auto end = std::min(text.find(';'), text.size());
        const auto part = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        if (part.find_first_not_of(' ') == std::string_view::npos) {
            continue;
        }
        const auto scale = model::parseScale(part);
        if (!scale) {
            return std::nullopt;
        }
        out.push_back(*scale);
    }
    return out.empty() ? std::nullopt : std::optional{std::move(out)};
}

} // namespace

PropertySheet describeSelection(const model::Document& document, std::span<const model::EntityId> selection, bool mayFollow) {
    const auto ucs = document.ucs();
    const auto entities = entitiesOf(document, selection);
    PropertySheet sheet;
    if (entities.empty()) {
        sheet.title = msg("No selection").shown();
        return sheet;
    }
    const auto typeIndex = entities.front()->geometry.index();
    const bool sameType = std::ranges::all_of(entities, [&](const auto* e) { return e->geometry.index() == typeIndex; });
    const auto count = entities.size();
    if (sameType) {
        const auto name = entityTypeName(entities.front()->geometry);
        sheet.title = count == 1 ? Message::ofProgram(name).shown() : msg("{} ({})", name, count).shown();
    } else {
        sheet.title = msg("All ({})", count).shown();
    }

    const auto layer = common<model::LayerId>(
        entities, [](const model::Entity& e) { return e.layerId; }, std::equal_to<>{}
    );
    const auto color = common<model::ColorRgb>(
        entities, [](const model::Entity& e) { return e.color; }, std::equal_to<>{}
    );
    PropertyRow layerRow{"layer", "General", "Layer", PropertyKind::Layer, std::nullopt, false};
    if (layer) {
        layerRow.value = *layer;
    }
    PropertyRow colorRow{"color", "General", "Color", PropertyKind::Color, std::nullopt, false};
    if (color) {
        colorRow.value = *color;
    }
    sheet.rows.push_back(std::move(colorRow));
    sheet.rows.push_back(std::move(layerRow));
    const auto linetype = common<model::LinetypeId>(
        entities, [](const model::Entity& e) { return e.linetype; }, std::equal_to<>{}
    );
    PropertyRow linetypeRow{"linetype", "General", "Linetype", PropertyKind::Linetype, std::nullopt, false};
    if (linetype) {
        linetypeRow.value = *linetype;
    }
    const auto scale = common<double>(
        entities, [](const model::Entity& e) { return e.linetypeScale; },
        [](double a, double b) { return geo::isClose(a, b); }
    );
    PropertyRow scaleRow{
        "linetype_scale", "General", "Linetype scale", PropertyKind::Factor, std::nullopt, false
    };
    if (scale) {
        scaleRow.value = *scale;
    }
    const auto lineweight = common<model::Lineweight>(
        entities, [](const model::Entity& e) { return e.lineweight; }, std::equal_to<>{}
    );
    PropertyRow lineweightRow{
        "lineweight", "General", "Lineweight", PropertyKind::Lineweight, std::nullopt, false
    };
    if (lineweight) {
        lineweightRow.value = *lineweight;
    }
    sheet.rows.push_back(std::move(linetypeRow));
    const auto lineText = [&](const model::Entity& e) { return core::commands::lineTextOf(document.resolveEntityLinetype(e)); };
    if (std::ranges::all_of(entities, [&](const auto* e) { return takesLineText(e->geometry) && lineText(*e).has_value(); })) {
        PropertyRow row{"line_text", "General", "Label in the line", PropertyKind::Content, std::nullopt, false};
        if (auto text = common<std::string>(entities, [&](const model::Entity& e) { return *lineText(e); }, std::equal_to<>{})) {
            row.value = std::move(*text);
        }
        sheet.rows.push_back(std::move(row));
    }
    sheet.rows.push_back(std::move(scaleRow));
    sheet.rows.push_back(std::move(lineweightRow));
    if (std::ranges::all_of(entities, [](const auto* e) { return model::annotationOf(e->geometry) != nullptr; })) {
        const auto annotation = [](const model::Entity& e) { return *model::annotationOf(e.geometry); };
        const bool byBlock = std::ranges::any_of(entities, [](const auto* e) { return std::holds_alternative<model::Insert>(e->geometry); });
        PropertyRow row{"annotative", "Annotation", "Annotative", PropertyKind::Flag, std::nullopt, byBlock};
        const auto on = common<bool>(entities, [&](const model::Entity& e) { return annotation(e).isOn(); }, std::equal_to<>{});
        if (on) {
            row.value = *on;
        }
        sheet.rows.push_back(std::move(row));
        if (on.value_or(false)) {
            PropertyRow scales{"annotation_scales", "Annotation", "Annotation scales", PropertyKind::Content, std::nullopt, false};
            if (auto text = common<std::string>(entities, [&](const model::Entity& e) { return scalesText(annotation(e)); }, std::equal_to<>{})) {
                scales.value = std::move(*text);
            }
            sheet.rows.push_back(std::move(scales));
            const auto isText = [](const auto* e) { return std::holds_alternative<geo::Text>(e->geometry); };
            if (std::ranges::all_of(entities, isText)) {
                PropertyRow height{"paper_height", "Annotation", "Height on paper", PropertyKind::Factor, std::nullopt, false};
                if (const auto value = common<double>(
                        entities, [](const model::Entity& e) { return paperHeight(std::get<geo::Text>(e.geometry)); },
                        [](double a, double b) { return geo::isClose(a, b); }
                    )) {
                    height.value = *value;
                }
                sheet.rows.push_back(std::move(height));
            }
        }
    }

    if (!sameType) {
        appendDataRows(sheet, document, entities);
        return sheet;
    }
    const auto contentRow = [&](const char* group, const char* label) {
        PropertyRow row{"content", group, label, PropertyKind::Content, std::nullopt, false};
        if (const auto content = common<std::string>(entities, contentOf, std::equal_to<>{})) {
            row.value = *content;
        }
        return row;
    };
    const auto textStyleRow = [&](const char* group) {
        PropertyRow row{"text_style", group, "Style", PropertyKind::TextStyle, std::nullopt, false};
        if (const auto name = common<std::string>(
                entities, [](const model::Entity& e) { return textStyleNameOf(e.geometry); }, std::equal_to<>{}
            )) {
            row.value = *name;
        }
        return row;
    };
    const auto styleRow = [&]<typename Object>(PropertyRow row, const Object&) {
        if (const auto name = common<std::string>(
                entities, [](const model::Entity& e) { return std::get<Object>(e.geometry).style.name; }, std::equal_to<>{}
            )) {
            row.value = *name;
        }
        return row;
    };
    // Most lines and viewports have nothing they could follow.
    const auto linkedRowIfAny = [&](const char* group) {
        constexpr std::size_t kMostLookedAt = 100;
        if (entities.size() <= kMostLookedAt
            && std::ranges::all_of(entities, [&](const auto* e) { return e->links || (mayFollow && model::linksOf(document, *e)); })) {
            sheet.rows.push_back(linkedRow(entities, group));
        }
    };
    std::visit(
        Overloaded{
            [&](const geo::LineSegment&) {
                appendGeometryRows(sheet, entities, ucs, lineProperties());
                linkedRowIfAny("Geometry");
            },
            [&](const geo::Circle&) { appendGeometryRows(sheet, entities, ucs, circleProperties()); },
            [&](const geo::Arc&) { appendGeometryRows(sheet, entities, ucs, arcProperties()); },
            [&](const geo::Point&) { appendGeometryRows(sheet, entities, ucs, pointProperties()); },
            [&](const geo::Ellipse&) { appendGeometryRows(sheet, entities, ucs, ellipseProperties()); },
            [&](const geo::ConstructionLine&) { appendGeometryRows(sheet, entities, ucs, constructionLineProperties()); },
            [&](const geo::Spline&) { appendGeometryRows(sheet, entities, ucs, splineProperties()); },
            [&](const model::SheetView&) {
                PropertyRow row{"view_scale", "Viewport", "Scale", PropertyKind::Scale, std::nullopt, false};
                if (const auto scale = common<double>(
                        entities, [](const model::Entity& e) { return std::get<model::SheetView>(e.geometry).scale; },
                        [](double a, double b) { return geo::isClose(a, b, 1e-9 * a); }
                    )) {
                    row.value = model::scaleText(*scale);
                }
                sheet.rows.push_back(std::move(row));
                appendGeometryRows(sheet, entities, ucs, sheetViewProperties());
                linkedRowIfAny("Viewport");
            },
            [&](const model::RasterImage&) {
                PropertyRow row{"file", "Image", "File", PropertyKind::Text, std::nullopt, true};
                if (const auto file = common<std::string>(
                        entities, [](const model::Entity& e) { return std::get<model::RasterImage>(e.geometry).file; },
                        std::equal_to<>{}
                    )) {
                    row.value = *file;
                }
                sheet.rows.push_back(std::move(row));
                const auto page = common<int>(
                    entities, [](const model::Entity& e) { return std::get<model::RasterImage>(e.geometry).page; }, std::equal_to<>{}
                );
                if (page && *page > 0) {
                    sheet.rows.push_back({"page", "Image", "Page", PropertyKind::Text, std::to_string(*page), true});
                }
                appendGeometryRows(sheet, entities, ucs, imageProperties());
            },
            [&](const model::Insert&) {
                PropertyRow row{"block", "Block", "Name", PropertyKind::Text, std::nullopt, true};
                if (const auto name = common<std::string>(
                        entities, [](const model::Entity& e) { return std::get<model::Insert>(e.geometry).blockName(); },
                        std::equal_to<>{}
                    )) {
                    row.value = *name;
                }
                sheet.rows.push_back(std::move(row));
                if (std::ranges::all_of(entities, [](const auto* e) { return model::canBeLinked(e->geometry); })) {
                    sheet.rows.push_back(linkedRow(entities, "Block")); // strokes of a slope
                }
                // The parameters and attributes all of them have.
                std::ranges::move(parameterRows(entities), std::back_inserter(sheet.rows));
                for (const auto* definition : model::attributesOf(*std::get<model::Insert>(entities.front()->geometry).block)) {
                    const auto& tag = definition->content;
                    const auto rowKey = std::string{kAttributeKey} + tag;
                    if (std::ranges::contains(sheet.rows, rowKey, &PropertyRow::key)
                        || std::ranges::any_of(entities, [&](const auto* e) { return valueOf(*e, tag) == nullptr; })) {
                        continue;
                    }
                    PropertyRow value{rowKey, "Attributes", tag, PropertyKind::Content, std::nullopt, false};
                    if (const auto text = common<std::string>(
                            entities, [&](const model::Entity& e) { return *valueOf(e, tag); }, std::equal_to<>{}
                        )) {
                        value.value = *text;
                    }
                    sheet.rows.push_back(std::move(value));
                }
                appendGeometryRows(sheet, entities, ucs, insertProperties());
            },
            [&](const geo::Text&) {
                if (std::ranges::all_of(entities, [](const auto* e) { return isDefinition(*e); })) {
                    sheet.title = (count == 1 ? msg("Block attribute") : msg("Block attribute ({})", count)).shown();
                    sheet.rows.push_back(contentRow("Attribute", "Name"));
                    const auto field = [&](const char* key, const char* label) {
                        PropertyRow row{key, "Attribute", label, PropertyKind::Content, std::nullopt, false};
                        const auto member = definitionField(key);
                        if (const auto text = common<std::string>(
                                entities,
                                [&](const model::Entity& e) { return (*std::get<geo::Text>(e.geometry).attribute).*member; },
                                std::equal_to<>{}
                            )) {
                            row.value = *text;
                        }
                        sheet.rows.push_back(std::move(row));
                    };
                    field("attribute_prompt", "Prompt");
                    field("attribute_default", "Default value");
                    PropertyRow hidden{"attribute_hidden", "Attribute", "Invisible", PropertyKind::Flag, std::nullopt, false};
                    if (const auto flag = common<bool>(
                            entities, [](const model::Entity& e) { return std::get<geo::Text>(e.geometry).attribute->hidden; },
                            std::equal_to<>{}
                        )) {
                        hidden.value = *flag;
                    }
                    sheet.rows.push_back(std::move(hidden));
                } else {
                    sheet.rows.push_back(contentRow("Text", "Contents"));
                }
                sheet.rows.push_back(textStyleRow("Text"));
                appendGeometryRows(sheet, entities, ucs, textProperties());
            },
            [&](const geo::Hatch&) {
                if (std::ranges::any_of(entities, [](const auto* e) { return std::get<geo::Hatch>(e->geometry).cover; })) {
                    auto properties = hatchProperties();
                    std::erase_if(properties, [](const auto& p) { return p.key != std::string_view{"area"}; });
                    appendGeometryRows(sheet, entities, ucs, properties);
                    return;
                }
                if (std::ranges::all_of(entities, [](const auto* e) { return std::get<geo::Hatch>(e->geometry).gradient.has_value(); })) {
                    appendGradientRows(sheet, entities);
                    auto properties = hatchProperties();
                    std::erase_if(properties, [](const auto& p) { return p.key == std::string_view{"scale"}; });
                    sheet.rows.push_back(linkedRow(entities, "Gradient"));
                    appendGeometryRows(sheet, entities, ucs, properties);
                    return;
                }
                PropertyRow row{"pattern", "Pattern", "Pattern", PropertyKind::HatchPattern, std::nullopt, false};
                if (const auto name = common<std::string>(
                        entities, [](const model::Entity& e) { return shownPattern(std::get<geo::Hatch>(e.geometry)); },
                        std::equal_to<>{}
                    )) {
                    row.value = *name;
                }
                sheet.rows.push_back(std::move(row));
                sheet.rows.push_back(linkedRow(entities, "Pattern"));
                appendGeometryRows(sheet, entities, ucs, hatchProperties());
            },
            [&](const geo::Region&) { appendGeometryRows(sheet, entities, ucs, regionProperties()); },
            [&](const geo::Table&) {
                PropertyRow style{"table_style", "Table", "Table style", PropertyKind::TableStyle, std::nullopt, false};
                if (const auto name = common<std::string>(
                        entities, [](const model::Entity& e) { return std::get<geo::Table>(e.geometry).style.name; },
                        std::equal_to<>{}
                    )) {
                    style.value = *name;
                }
                sheet.rows.push_back(std::move(style));
                const auto flagRow = [&](const char* key, const char* label, bool geo::Table::*member) {
                    PropertyRow row{key, "Table", label, PropertyKind::Flag, std::nullopt, false};
                    if (const auto flag = common<bool>(
                            entities, [member](const model::Entity& e) { return std::get<geo::Table>(e.geometry).*member; },
                            std::equal_to<>{}
                        )) {
                        row.value = *flag;
                    }
                    sheet.rows.push_back(std::move(row));
                };
                flagRow("title", "Title", &geo::Table::title);
                flagRow("header", "Header", &geo::Table::header);
                appendGeometryRows(sheet, entities, ucs, tableProperties());
            },
            [&](const geo::Leader& leader) {
                sheet.rows.push_back(styleRow({"leader_style", "Leader", "Leader style", PropertyKind::LeaderStyle, std::nullopt, false}, leader));
                sheet.rows.push_back(contentRow("Leader", "Text"));
                appendGeometryRows(sheet, entities, ucs, leaderProperties());
            },
            [&](const model::Multiline& line) {
                sheet.rows.push_back(
                    styleRow({"multiline_style", "Multiline", "Multiline style", PropertyKind::MultilineStyle, std::nullopt, false}, line)
                );
                appendGeometryRows(sheet, entities, ucs, multilineProperties());
            },
            [&](const geo::Dimension& d) {
                sheet.rows.push_back(styleRow({"dim_style", "Dimension", "Dimension style", PropertyKind::DimensionStyle, std::nullopt, false}, d));
                sheet.rows.push_back(contentRow("Dimension", "Text"));
                const auto measured = common<double>(
                    entities, [](const model::Entity& e) { return std::get<geo::Dimension>(e.geometry).value(); },
                    sameNumber
                );
                PropertyRow valueRow{
                    "measurement", "Dimension", "Measurement",
                    d.kind == geo::DimensionKind::Angular ? PropertyKind::Span : PropertyKind::Number,
                    std::nullopt, true
                };
                if (measured) {
                    valueRow.value = *measured;
                }
                sheet.rows.push_back(std::move(valueRow));
                sheet.rows.push_back(linkedRow(entities, "Dimension"));
                appendGeometryRows(sheet, entities, ucs, dimensionProperties(d));
            },
            [&](const geo::Polyline&) {
                const auto closed = common<bool>(
                    entities, [](const model::Entity& e) { return std::get<geo::Polyline>(e.geometry).closed; },
                    std::equal_to<>{}
                );
                PropertyRow closedRow{"closed", "Geometry", "Closed", PropertyKind::Flag, std::nullopt, false};
                if (closed) {
                    closedRow.value = *closed;
                }
                sheet.rows.push_back(std::move(closedRow));
                appendGeometryRows(sheet, entities, ucs, polylineProperties(closed.value_or(false)));
                const bool varies = std::ranges::any_of(
                    entities, [](const model::Entity* e) { return !geo::commonWidth(std::get<geo::Polyline>(e->geometry)); }
                );
                if (varies) {
                    std::ranges::find(sheet.rows, "globalWidth", &PropertyRow::key)->value.reset();
                }
            },
        },
        entities.front()->geometry
    );
    appendDataRows(sheet, document, entities);
    return sheet;
}

bool isDataRow(const PropertyRow& row) noexcept {
    return row.key.starts_with(kDataKey);
}

std::vector<PropertyRow> dataSetRows(const model::Document& document, std::span<const model::EntityId> selection) {
    const auto entities = entitiesOf(document, selection);
    if (entities.empty()) {
        return {};
    }
    PropertyRow add{std::string{kAddDataSetKey}, "Data", "Add set", PropertyKind::Pick, std::nullopt};
    PropertyRow remove{std::string{kRemoveDataSetKey}, "Data", "Remove set", PropertyKind::Pick, std::nullopt};
    for (const auto& set : document.dataSets()) {
        const auto having = std::ranges::count_if(entities, [&](const auto* e) { return hasDataSet(*e, set.name); });
        if (std::cmp_less(having, entities.size())) {
            add.options.push_back(set.name);
        }
        if (having > 0) {
            remove.options.push_back(set.name);
        }
    }
    std::vector<PropertyRow> rows{std::move(add)};
    if (!remove.options.empty()) {
        rows.push_back(std::move(remove));
    }
    return rows;
}

PropertySheet mostUsed(PropertySheet sheet) {
    static constexpr auto kKeys = std::to_array<std::string_view>({
        "color", "layer", "linetype", "content", "text_style", "height", "rotation", "radius", "majorRadius", "minorRadius",
        "length", "arcLength", "globalWidth", "closed", "area", "block", "scale", "pattern", "dim_style", "measurement",
        "leader_style", "multiline_style", "table_style", "view_scale", "file",
    });
    std::erase_if(sheet.rows, [](const PropertyRow& row) { return !std::ranges::contains(kKeys, row.key); });
    return sheet;
}

std::string valueText(const model::Document& document, const PropertyRow& row) {
    if (!row.value) {
        return msg("*VARIES*").shown();
    }
    const auto& units = document.units();
    return std::visit(
        Overloaded{
            [](const std::string& text) { return text; },
            [&](double value) {
                const double radians = geo::Angle::fromDegrees(value).radians();
                switch (row.kind) {
                    case PropertyKind::Number: return model::formatLength(units, value);
                    case PropertyKind::Angle: return model::formatDirection(document, radians);
                    case PropertyKind::Turn: return model::formatTurn(document, radians);
                    case PropertyKind::Span: return model::formatSpan(units, radians);
                    case PropertyKind::Count: return std::format("{:.0f}", value);
                    default: break;
                }
                return row.key == "area" ? model::formatArea(units, value) : std::format("{:.4f}", value);
            },
            [&](model::LayerId id) {
                const auto* layer = document.findLayer(id);
                return layer != nullptr ? layer->name : std::string{};
            },
            [](const model::ColorRgb& color) {
                return color.byLayer   ? msg("ByLayer").shown()
                       : color.byBlock ? msg("ByBlock").shown()
                                       : std::format("{},{},{}", color.r, color.g, color.b);
            },
            [](bool flag) { return Message{flag ? "Yes" : "No"}.shown(); },
            [&](model::LinetypeId id) {
                const auto* linetype = document.findLinetype(id);
                return id.isByLayer() || linetype == nullptr ? msg("ByLayer").shown() : linetype->name;
            },
            [](model::Lineweight weight) {
                return weight.isByLayer()                          ? msg("ByLayer").shown()
                       : weight == model::Lineweight::standard()   ? msg("Default").shown()
                                                                   : std::format("{:.2f} mm", weight.hundredths / 100.0);
            },
        },
        *row.value
    );
}

std::optional<double> parseNumber(const model::DrawingUnits& units, double ucs, PropertyKind kind, std::string text) {
    std::ranges::replace(text, ',', '.');
    const auto degrees = [](double radians) { return geo::Angle::fromRadians(radians).degrees(); };
    const auto inWorld = [&](double radians) { return degrees(radians) + ucs; };
    switch (kind) {
        case PropertyKind::Angle: return model::parseDirection(units, text).transform(inWorld);
        case PropertyKind::Turn: return model::parseTurn(units, text).transform(inWorld);
        case PropertyKind::Span: return model::parseSpan(units, text).transform(degrees);
        default: return model::parseLength(units, text);
    }
}

std::unique_ptr<core::commands::Command> makePropertyChange(
    const model::Document& document,
    std::span<const model::EntityId> selection,
    std::string_view key,
    const PropertyValue& value
) {
    const auto entities = entitiesOf(document, selection);
    if (entities.empty()) {
        return nullptr;
    }
    if (key == kAddDataSetKey || key == kRemoveDataSetKey || key.starts_with(kDataKey)) {
        return makeDataChange(document, selection, key, value);
    }
    std::optional<std::vector<model::Entity>> after;

    if (key == "layer") {
        const auto* layer = std::get_if<model::LayerId>(&value);
        if (layer == nullptr || document.findLayer(*layer) == nullptr) {
            return nullptr;
        }
        after.emplace();
        for (const auto* e : entities) {
            auto updated = *e;
            updated.layerId = *layer;
            after->push_back(std::move(updated));
        }
    } else if (key == "color") {
        const auto* color = std::get_if<model::ColorRgb>(&value);
        if (color == nullptr) {
            return nullptr;
        }
        after.emplace();
        for (const auto* e : entities) {
            auto updated = *e;
            updated.color = *color;
            after->push_back(std::move(updated));
        }
    } else if (key == "linetype") {
        const auto* linetype = std::get_if<model::LinetypeId>(&value);
        if (linetype == nullptr || (!linetype->isByLayer() && document.findLinetype(*linetype) == nullptr)) {
            return nullptr;
        }
        after = withEach(entities, [&](model::Entity& e) { e.linetype = *linetype; });
    } else if (key == "line_text") {
        const auto* text = std::get_if<std::string>(&value);
        const auto differs = [&](const auto* e) {
            return core::commands::lineTextOf(document.resolveEntityLinetype(*e)).value_or(*text) != *text;
        };
        if (text == nullptr || !core::commands::isValidLineText(*text) || std::ranges::none_of(entities, differs)) {
            return nullptr;
        }
        return std::make_unique<core::commands::SetLineTextCommand>(std::vector(selection.begin(), selection.end()), *text);
    } else if (key == "lineweight") {
        const auto* weight = std::get_if<model::Lineweight>(&value);
        if (weight == nullptr) {
            return nullptr;
        }
        after = withEach(entities, [&](model::Entity& e) { e.lineweight = *weight; });
    } else if (key == "annotative" || key == "annotation_scales" || key == "paper_height") {
        if (!std::ranges::all_of(entities, [](const auto* e) { return model::annotationOf(e->geometry) != nullptr; })) {
            return nullptr;
        }
        const auto scaleOf = [&](const model::Entity& e) { return e.space.isModel() ? document.annotation().scale : 1.0; };
        if (const auto* on = std::get_if<bool>(&value); on != nullptr && key == "annotative") {
            after = withEach(entities, [&](model::Entity& e) {
                if (model::isAnnotative(e.geometry) != *on) {
                    model::setScales(e.geometry, *on ? std::vector{scaleOf(e)} : std::vector<double>{}, scaleOf(e));
                }
            });
        } else if (const auto* text = std::get_if<std::string>(&value); text != nullptr && key == "annotation_scales") {
            const auto scales = scalesFrom(*text);
            if (!scales) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) { model::setScales(e.geometry, *scales, scaleOf(e)); });
        } else if (const auto* height = std::get_if<double>(&value); height != nullptr && std::isfinite(*height) && *height > geo::kDefaultEps) {
            after = withEach(entities, [&](model::Entity& e) {
                if (auto* one = std::get_if<geo::Text>(&e.geometry)) {
                    one->height = *height * one->annotation.unitsPerMm();
                }
            });
        }
        if (!after) {
            return nullptr;
        }
    } else if (key == "linetype_scale") {
        const auto* scale = std::get_if<double>(&value);
        if (scale == nullptr || !std::isfinite(*scale) || *scale <= 0.0) {
            return nullptr;
        }
        after = withEach(entities, [&](model::Entity& e) { e.linetypeScale = *scale; });
    } else {
        const auto typeIndex = entities.front()->geometry.index();
        if (!std::ranges::all_of(entities, [&](const auto* e) { return e->geometry.index() == typeIndex; })) {
            return nullptr;
        }
        if (key == "closed") {
            const auto* flag = std::get_if<bool>(&value);
            if (flag == nullptr || !std::holds_alternative<geo::Polyline>(entities.front()->geometry)) {
                return nullptr;
            }
            after.emplace();
            for (const auto* e : entities) {
                auto updated = *e;
                auto& poly = std::get<geo::Polyline>(updated.geometry);
                if (*flag && poly.vertices.size() < 3) {
                    return nullptr;
                }
                poly.closed = *flag;
                after->push_back(std::move(updated));
            }
        } else if (key == "linked") {
            const auto* flag = std::get_if<bool>(&value);
            if (flag == nullptr || !model::canBeLinked(entities.front()->geometry)) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) {
                if (!*flag) {
                    e.links.reset();
                } else if (!e.links || !e.links->holds()) {
                    e.links = model::linksOf(document, e); // null when it is on nothing
                    if (auto* d = std::get_if<geo::Dimension>(&e.geometry); d != nullptr && e.links && e.links->through) {
                        d->viewFactor = 1.0 / e.links->through->as.scale;
                    }
                }
            });
        } else if (key == "title" || key == "header") {
            const auto* flag = std::get_if<bool>(&value);
            if (flag == nullptr || !std::holds_alternative<geo::Table>(entities.front()->geometry)) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) {
                if (auto& table = std::get<geo::Table>(e.geometry); key == "title") {
                    table.setTitle(*flag);
                } else {
                    table.header = *flag;
                }
            });
        } else if (key == "content") {
            const auto* typed = std::get_if<std::string>(&value);
            const auto& front = entities.front()->geometry;
            const bool mayBeBlank = takesDimensionStyle(front) || takesLeaderStyle(front);
            if (typed == nullptr || (!mayBeBlank && !std::holds_alternative<geo::Text>(front))) {
                return nullptr;
            }
            const bool blank = typed->find_first_not_of(' ') == std::string::npos;
            if (blank && !mayBeBlank) {
                return nullptr;
            }
            const auto content = replaceAll(*typed, "\\P", "\n");
            if (std::ranges::any_of(entities, [](const auto* e) { return isDefinition(*e); })
                && !model::isValidAttributeTag(content)) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) {
                if (auto* d = std::get_if<geo::Dimension>(&e.geometry)) {
                    d->text = blank || content == "<>" ? std::string{} : content; // the measured value again
                } else if (auto* leader = std::get_if<geo::Leader>(&e.geometry)) {
                    leader->text = blank ? std::string{} : content;
                } else {
                    std::get<geo::Text>(e.geometry).setContent(content);
                }
            });
        } else if (key.starts_with(kParameterKey) || key.starts_with(kAlongYKey) || key.starts_with(kChoiceKey)
                   || key.starts_with(kLookKey)) {
            if (std::ranges::any_of(entities, [&](const auto* e) { return withParameter(*e, key, value) == nullptr; })) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) { std::get<model::Insert>(e.geometry).block = withParameter(e, key, value); });
        } else if (key.starts_with(kAttributeKey)) {
            const auto tag = key.substr(kAttributeKey.size());
            const auto* typed = std::get_if<std::string>(&value);
            if (typed == nullptr || !std::holds_alternative<model::Insert>(entities.front()->geometry)
                || std::ranges::any_of(entities, [&](const auto* e) { return valueOf(*e, tag) == nullptr; })) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) {
                if (*valueOf(e, tag) != *typed) {
                    model::setAttributeValue(std::get<model::Insert>(e.geometry), tag, *typed);
                }
            });
        } else if (const auto field = definitionField(key); field != nullptr || key == "attribute_hidden") {
            const auto* typed = std::get_if<std::string>(&value);
            const auto* flag = std::get_if<bool>(&value);
            if ((field != nullptr ? typed == nullptr : flag == nullptr)
                || !std::ranges::all_of(entities, [](const auto* e) { return isDefinition(*e); })) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) {
                auto& attribute = *std::get<geo::Text>(e.geometry).attribute;
                if (field != nullptr) {
                    attribute.*field = *typed;
                } else {
                    attribute.hidden = *flag;
                }
            });
        } else if (key == "view_scale") {
            const auto* typed = std::get_if<std::string>(&value);
            const auto scale = typed != nullptr ? model::parseScale(*typed) : std::nullopt;
            if (!scale || !std::holds_alternative<model::SheetView>(entities.front()->geometry)) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) { std::get<model::SheetView>(e.geometry).scale = *scale; });
        } else if (key.starts_with("gradient_")) {
            const auto isGradient = [](const model::Entity* e) {
                const auto* hatch = std::get_if<geo::Hatch>(&e->geometry);
                return hatch != nullptr && hatch->gradient.has_value();
            };
            bool valid = std::ranges::all_of(entities, isGradient);
            if (!valid) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) {
                valid = changeGradient(*std::get<geo::Hatch>(e.geometry).gradient, key, value) && valid;
            });
            if (!valid) {
                return nullptr;
            }
        } else if (key == "pattern") {
            const auto* name = std::get_if<std::string>(&value);
            const auto* pattern = name != nullptr ? geo::findHatchPattern(*name) : nullptr;
            if (pattern == nullptr || !std::holds_alternative<geo::Hatch>(entities.front()->geometry)) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) {
                if (auto& hatch = std::get<geo::Hatch>(e.geometry); hatch.gradient || hatch.pattern.name != pattern->name) {
                    hatch.pattern = *pattern;
                    hatch.gradient.reset();
                }
            });
        } else if (key == "text_style") {
            const auto* name = std::get_if<std::string>(&value);
            const auto* style = name != nullptr ? document.findTextStyle(*name) : nullptr;
            if (style == nullptr || !takesTextStyle(entities.front()->geometry)) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) {
                if (auto& text = std::get<geo::Text>(e.geometry); text.style.name != style->name) {
                    text.style = *style;
                    text.widthFactor.reset(); // a newly chosen style shows as it is
                    text.oblique.reset();
                }
            });
        } else if (key == "table_style") {
            const auto* name = std::get_if<std::string>(&value);
            const auto* style = name != nullptr ? document.findTableStyle(*name) : nullptr;
            if (style == nullptr || !takesTableStyle(entities.front()->geometry)) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) { std::get<geo::Table>(e.geometry).style = *style; });
        } else if (key == "dim_style") {
            const auto* name = std::get_if<std::string>(&value);
            const auto* style = name != nullptr ? document.findDimensionStyle(*name) : nullptr;
            if (style == nullptr || !takesDimensionStyle(entities.front()->geometry)) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) { std::get<geo::Dimension>(e.geometry).style = *style; });
        } else if (key == "leader_style") {
            const auto* name = std::get_if<std::string>(&value);
            const auto* style = name != nullptr ? document.findLeaderStyle(*name) : nullptr;
            if (style == nullptr || !takesLeaderStyle(entities.front()->geometry)) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) { std::get<geo::Leader>(e.geometry).style = *style; });
        } else if (key == "multiline_style") {
            const auto* name = std::get_if<std::string>(&value);
            const auto* style = name != nullptr ? document.findMultilineStyle(*name) : nullptr;
            if (style == nullptr || !std::holds_alternative<model::Multiline>(entities.front()->geometry)) {
                return nullptr;
            }
            after = withEach(entities, [&](model::Entity& e) { std::get<model::Multiline>(e.geometry).style = *style; });
        } else {
            const auto* number = std::get_if<double>(&value);
            if (number == nullptr || !std::isfinite(*number)) {
                return nullptr;
            }
            after = std::visit(
                Overloaded{
                    [&](const geo::LineSegment&) { return editGeometry(entities, document.ucs(), lineProperties(), key, *number); },
                    [&](const geo::Circle&) { return editGeometry(entities, document.ucs(), circleProperties(), key, *number); },
                    [&](const geo::Arc&) { return editGeometry(entities, document.ucs(), arcProperties(), key, *number); },
                    [&](const geo::Point&) { return editGeometry(entities, document.ucs(), pointProperties(), key, *number); },
                    [&](const geo::Ellipse&) { return editGeometry(entities, document.ucs(), ellipseProperties(), key, *number); },
                    [&](const geo::ConstructionLine&) { return editGeometry(entities, document.ucs(), constructionLineProperties(), key, *number); },
                    [&](const geo::Spline&) { return editGeometry(entities, document.ucs(), splineProperties(), key, *number); },
                    [&](const geo::Text&) { return editGeometry(entities, document.ucs(), textProperties(), key, *number); },
                    [&](const geo::Polyline&) { return editGeometry(entities, document.ucs(), polylineProperties(false), key, *number); },
                    [&](const geo::Dimension& d) { return editGeometry(entities, document.ucs(), dimensionProperties(d), key, *number); },
                    [&](const geo::Table&) { return editGeometry(entities, document.ucs(), tableProperties(), key, *number); },
                    [&](const geo::Leader&) { return editGeometry(entities, document.ucs(), leaderProperties(), key, *number); },
                    [&](const model::Multiline&) { return editGeometry(entities, document.ucs(), multilineProperties(), key, *number); },
                    [&](const geo::Region&) { return editGeometry(entities, document.ucs(), regionProperties(), key, *number); },
                    [&](const geo::Hatch&) { return editGeometry(entities, document.ucs(), hatchProperties(), key, *number); },
                    [&](const model::Insert&) { return editGeometry(entities, document.ucs(), insertProperties(), key, *number); },
                    [&](const model::SheetView&) { return editGeometry(entities, document.ucs(), sheetViewProperties(), key, *number); },
                    [&](const model::RasterImage&) { return editGeometry(entities, document.ucs(), imageProperties(), key, *number); },
                },
                entities.front()->geometry
            );
        }
    }
    if (!after) {
        return nullptr;
    }

    // Keep only objects that actually change; nothing changing means no command.
    std::vector<model::Entity> before;
    std::vector<model::Entity> changed;
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const auto& old = *entities[i];
        const auto& updated = (*after)[i];
        const bool same = old.layerId == updated.layerId && old.color == updated.color
            && old.links == updated.links
            && old.linetype == updated.linetype && old.lineweight == updated.lineweight
            && geo::isClose(old.linetypeScale, updated.linetypeScale, 1e-12)
            && old.geometry.index() == updated.geometry.index()
            && (model::annotationOf(old.geometry) == nullptr
                || *model::annotationOf(old.geometry) == *model::annotationOf(updated.geometry))
            && std::visit(
                [&](const auto& g) {
                    using G = std::decay_t<decltype(g)>;
                    const auto& h = std::get<G>(updated.geometry);
                    if constexpr (std::is_same_v<G, geo::LineSegment>) {
                        return geo::areClose(g.start, h.start, 1e-12) && geo::areClose(g.end, h.end, 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Circle>) {
                        return geo::areClose(g.center, h.center, 1e-12) && geo::isClose(g.radius, h.radius, 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Arc>) {
                        return geo::areClose(g.center, h.center, 1e-12) && geo::isClose(g.radius, h.radius, 1e-12)
                            && geo::isClose(g.startAngle.radians(), h.startAngle.radians(), 1e-12)
                            && geo::isClose(g.endAngle.radians(), h.endAngle.radians(), 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Point>) {
                        return geo::areClose(g.position, h.position, 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::ConstructionLine>) {
                        return geo::areClose(g.base, h.base, 1e-12) && geo::areClose(g.direction, h.direction, 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Ellipse>) {
                        return geo::areClose(g.center, h.center, 1e-12) && geo::areClose(g.majorAxis, h.majorAxis, 1e-12)
                            && geo::isClose(g.ratio, h.ratio, 1e-12)
                            && geo::isClose(g.startParam.radians(), h.startParam.radians(), 1e-12)
                            && geo::isClose(g.endParam.radians(), h.endParam.radians(), 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Text>) {
                        return geo::areClose(g.position, h.position, 1e-12) && geo::isClose(g.height, h.height, 1e-12)
                            && geo::isClose(g.rotation.radians(), h.rotation.radians(), 1e-12) && g.content == h.content
                            && g.style.name == h.style.name
                            && g.attribute == h.attribute
                            && g.runs == h.runs && g.paragraphs == h.paragraphs && geo::isClose(g.columnWidth, h.columnWidth, 1e-12)
                            && geo::isClose(g.spacingFactor, h.spacingFactor, 1e-12)
                            && geo::isClose(g.shownWidthFactor(), h.shownWidthFactor(), 1e-12)
                            && geo::isClose(g.shownOblique().radians(), h.shownOblique().radians(), 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Hatch>) {
                        return g.cover == h.cover && g.gradient == h.gradient && g.pattern.name == h.pattern.name && geo::isClose(g.scale, h.scale, 1e-12)
                            && geo::isClose(g.rotation.radians(), h.rotation.radians(), 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Spline> || std::is_same_v<G, geo::Region>) {
                        return true; // nothing of these is edited here
                    } else if constexpr (std::is_same_v<G, model::RasterImage>) {
                        return geo::areClose(g.position, h.position, 1e-12) && geo::areClose(g.u, h.u, 1e-12)
                            && geo::areClose(g.v, h.v, 1e-12) && g.brightness == h.brightness && g.contrast == h.contrast
                            && g.fade == h.fade;
                    } else if constexpr (std::is_same_v<G, model::SheetView>) {
                        return geo::areClose(g.center, h.center, 1e-12) && geo::isClose(g.width, h.width, 1e-12)
                            && geo::isClose(g.height, h.height, 1e-12)
                            && geo::areClose(g.viewCenter, h.viewCenter, 1e-12)
                            && geo::isClose(g.scale, h.scale, 1e-9 * g.scale);
                    } else if constexpr (std::is_same_v<G, model::Insert>) {
                        return geo::areClose(g.position, h.position, 1e-12) && geo::isClose(g.scaleX, h.scaleX, 1e-12)
                            && geo::isClose(g.scaleY, h.scaleY, 1e-12)
                            && g.block == h.block && g.attributes == h.attributes
                            && geo::isClose(g.rotation.radians(), h.rotation.radians(), 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Dimension>) {
                        return g.text == h.text && g.style == h.style && geo::isClose(g.viewFactor, h.viewFactor, 1e-12);
                    } else if constexpr (std::is_same_v<G, model::Multiline>) {
                        return g.style == h.style && geo::isClose(g.scale, h.scale, 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Table>) {
                        return g.title == h.title && g.header == h.header && g.style == h.style && geo::areClose(g.position, h.position, 1e-12)
                            && geo::isClose(g.scale, h.scale, 1e-12)
                            && geo::isClose(g.rotation.radians(), h.rotation.radians(), 1e-12);
                    } else if constexpr (std::is_same_v<G, geo::Leader>) {
                        return g.text == h.text && g.style == h.style && std::ranges::equal(g.points, h.points, [](const auto& p, const auto& q) {
                                   return geo::areClose(p, q, 1e-12);
                               })
                            && geo::isClose(g.rotation.radians(), h.rotation.radians(), 1e-12);
                    } else {
                        static_assert(std::is_same_v<G, geo::Polyline>);
                        return g.closed == h.closed && std::ranges::equal(g.vertices, h.vertices, [](const auto& v, const auto& w) {
                                   return geo::isClose(v.startWidth, w.startWidth, 1e-12) && geo::isClose(v.endWidth, w.endWidth, 1e-12);
                               });
                    }
                },
                old.geometry
            );
        if (!same) {
            before.push_back(old);
            changed.push_back(updated);
        }
    }
    if (changed.empty()) {
        return nullptr;
    }
    return std::make_unique<core::commands::ModifyEntitiesCommand>(
        std::move(before), std::move(changed), "PROPERTIES"
    );
}

// --- QSELECT ----------------------------------------------------------------

bool canBeSelected(const model::Document& document, const model::Entity& entity) {
    if (entity.space != document.currentSpace() || document.isOutOfReach(entity)) {
        return false;
    }
    const auto* layer = document.findLayer(entity.layerId);
    return layer == nullptr || (layer->visible && !layer->frozen && !layer->locked);
}

std::vector<model::EntityId> quickSelect(
    const model::Document& document,
    const QuickSelectQuery& query,
    std::span<const model::EntityId> currentSelection
) {
    const auto typeMatches = [&](const model::EntityGeometry& g) {
        switch (query.type) {
            case QuickSelectType::Any:
                return true;
            case QuickSelectType::Line:
                return std::holds_alternative<geo::LineSegment>(g);
            case QuickSelectType::ConstructionLine:
            case QuickSelectType::Ray: {
                const auto* line = std::get_if<geo::ConstructionLine>(&g);
                return line != nullptr && line->ray == (query.type == QuickSelectType::Ray);
            }
            case QuickSelectType::Circle:
                return std::holds_alternative<geo::Circle>(g);
            case QuickSelectType::Arc:
                return std::holds_alternative<geo::Arc>(g);
            case QuickSelectType::Polyline:
                return std::holds_alternative<geo::Polyline>(g);
            case QuickSelectType::Multiline:
                return std::holds_alternative<model::Multiline>(g);
            case QuickSelectType::Point:
                return std::holds_alternative<geo::Point>(g);
            case QuickSelectType::Ellipse:
                return std::holds_alternative<geo::Ellipse>(g);
            case QuickSelectType::Spline:
                return std::holds_alternative<geo::Spline>(g);
            case QuickSelectType::Text:
                return std::holds_alternative<geo::Text>(g);
            case QuickSelectType::Dimension:
                return std::holds_alternative<geo::Dimension>(g);
            case QuickSelectType::Table:
                return std::holds_alternative<geo::Table>(g);
            case QuickSelectType::Leader:
                return std::holds_alternative<geo::Leader>(g);
            case QuickSelectType::Hatch:
                return model::isGroundHatch(g);
            case QuickSelectType::Region:
                return std::holds_alternative<geo::Region>(g);
            case QuickSelectType::Insert:
                return std::holds_alternative<model::Insert>(g);
            case QuickSelectType::Image:
                return std::holds_alternative<model::RasterImage>(g);
        }
        return false;
    };
    std::vector<model::EntityId> out;
    for (const auto& entity : document.entities()) {
        if (!canBeSelected(document, entity)) {
            continue;
        }
        if (query.withinSelection && std::ranges::find(currentSelection, entity.id) == currentSelection.end()) {
            continue;
        }
        if (!typeMatches(entity.geometry)) {
            continue;
        }
        if (query.layer && ((entity.layerId == *query.layer) == query.layerNot)) {
            continue;
        }
        if (query.color && ((entity.color == *query.color) == query.colorNot)) {
            continue;
        }
        out.push_back(entity.id);
    }
    return out;
}

} // namespace pongocad::tools
