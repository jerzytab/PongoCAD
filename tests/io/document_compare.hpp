#pragma once

// Shared helpers for io round-trip tests: build a document that uses every
// entity type and compare two documents field by field.

#include <pongocad/core/geometry/Dimension.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Spline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Document.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::test {

using core::geometry::Angle;
using core::geometry::Arc;
using core::geometry::Circle;
using core::geometry::isClose;
using core::geometry::LineSegment;
using core::geometry::Polyline;
using core::geometry::PolylineVertex;
using core::geometry::Vec2;
using core::model::ColorRgb;
using core::model::Document;
using core::model::Entity;
using core::model::Layer;

inline bool samePoint(const Vec2& a, const Vec2& b, double eps) {
    return isClose(a.x, b.x, eps) && isClose(a.y, b.y, eps);
}

inline bool samePattern(const core::geometry::LinePattern& a, const core::geometry::LinePattern& b, double eps) {
    const auto sameNumber = [eps](double x, double y) { return isClose(x, y, eps); };
    const auto sameStroke = [eps](const auto& x, const auto& y) {
        return std::ranges::equal(x, y, [eps](const Vec2& p, const Vec2& q) { return samePoint(p, q, eps); });
    };
    return a.fromEnds == b.fromEnds && std::ranges::equal(a.dashes, b.dashes, sameNumber)
        && std::ranges::equal(a.marks, b.marks, [&](const auto& x, const auto& y) {
               return sameNumber(x.at, y.at) && sameNumber(x.offset, y.offset) && sameNumber(x.height, y.height) && x.text == y.text
                   && x.filled == y.filled && std::ranges::equal(x.strokes, y.strokes, sameStroke);
           });
}

inline bool sameGeometry(const core::model::EntityGeometry& a, const core::model::EntityGeometry& b, double eps) {
    if (a.index() != b.index()) {
        return false;
    }
    return std::visit(
        [&](const auto& lhs) {
            using T = std::decay_t<decltype(lhs)>;
            const auto& rhs = std::get<T>(b);
            if constexpr (std::is_same_v<T, LineSegment>) {
                return samePoint(lhs.start, rhs.start, eps) && samePoint(lhs.end, rhs.end, eps);
            } else if constexpr (std::is_same_v<T, Circle>) {
                return samePoint(lhs.center, rhs.center, eps) && isClose(lhs.radius, rhs.radius, eps);
            } else if constexpr (std::is_same_v<T, Arc>) {
                return samePoint(lhs.center, rhs.center, eps) && isClose(lhs.radius, rhs.radius, eps)
                    && isClose(lhs.startPoint().x, rhs.startPoint().x, eps)
                    && isClose(lhs.startPoint().y, rhs.startPoint().y, eps)
                    && isClose(lhs.endPoint().x, rhs.endPoint().x, eps)
                    && isClose(lhs.endPoint().y, rhs.endPoint().y, eps);
            } else if constexpr (std::is_same_v<T, core::geometry::Point>) {
                return samePoint(lhs.position, rhs.position, eps);
            } else if constexpr (std::is_same_v<T, core::geometry::ConstructionLine>) {
                return samePoint(lhs.base, rhs.base, eps) && samePoint(lhs.direction, rhs.direction, eps) && lhs.ray == rhs.ray;
            } else if constexpr (std::is_same_v<T, core::geometry::Ellipse>) {
                return samePoint(lhs.center, rhs.center, eps) && samePoint(lhs.majorAxis, rhs.majorAxis, eps)
                    && isClose(lhs.ratio, rhs.ratio, eps) && lhs.isFull() == rhs.isFull()
                    && samePoint(lhs.startPoint(), rhs.startPoint(), eps)
                    && samePoint(lhs.endPoint(), rhs.endPoint(), eps);
            } else if constexpr (std::is_same_v<T, core::geometry::Dimension>) {
                const auto ends = lhs.lineEnds();
                const auto otherEnds = rhs.lineEnds();
                return lhs.kind == rhs.kind && samePoint(lhs.first, rhs.first, eps)
                    && samePoint(lhs.second, rhs.second, eps) && samePoint(lhs.vertex, rhs.vertex, eps)
                    && samePoint(ends[0], otherEnds[0], eps) && samePoint(ends[1], otherEnds[1], eps)
                    && isClose(lhs.value(), rhs.value(), 1e-6) && lhs.text == rhs.text
                    && lhs.textShift.has_value() == rhs.textShift.has_value()
                    && samePoint(lhs.parts().text.position, rhs.parts().text.position, 1e-6)
                    && lhs.style == rhs.style;
            } else if constexpr (std::is_same_v<T, core::geometry::Table>) {
                const auto sameSizes = [eps](const std::vector<double>& p, const std::vector<double>& q) {
                    return std::ranges::equal(p, q, [eps](double x, double y) { return isClose(x, y, eps); });
                };
                return samePoint(lhs.position, rhs.position, eps) && lhs.cells == rhs.cells && lhs.title == rhs.title
                    && isClose(lhs.rotation.radians(), rhs.rotation.radians(), 1e-9) && lhs.align == rhs.align
                    && isClose(lhs.scale, rhs.scale, eps) && lhs.style == rhs.style
                    && lhs.header == rhs.header && lhs.merged == rhs.merged
                    && sameSizes(lhs.columns, rhs.columns) && sameSizes(lhs.rows, rhs.rows);
            } else if constexpr (std::is_same_v<T, core::geometry::Leader>) {
                return std::ranges::equal(lhs.points, rhs.points, [eps](const Vec2& p, const Vec2& q) { return samePoint(p, q, eps); })
                    && lhs.text == rhs.text && isClose(lhs.rotation.radians(), rhs.rotation.radians(), 1e-9)
                    && lhs.style == rhs.style;
            } else if constexpr (std::is_same_v<T, core::geometry::Spline>) {
                const auto samePoints = [eps](const std::vector<Vec2>& p, const std::vector<Vec2>& q) {
                    return std::ranges::equal(p, q, [eps](const Vec2& x, const Vec2& y) { return samePoint(x, y, eps); });
                };
                const auto sameNumbers = [eps](const std::vector<double>& p, const std::vector<double>& q) {
                    return std::ranges::equal(p, q, [eps](double x, double y) { return isClose(x, y, eps); });
                };
                return lhs.degree == rhs.degree && lhs.closed == rhs.closed && samePoints(lhs.controls, rhs.controls)
                    && samePoints(lhs.fitPoints, rhs.fitPoints) && sameNumbers(lhs.knots, rhs.knots)
                    && sameNumbers(lhs.weights, rhs.weights);
            } else if constexpr (std::is_same_v<T, core::model::RasterImage>) {
                return samePoint(lhs.position, rhs.position, eps) && samePoint(lhs.u, rhs.u, eps) && samePoint(lhs.v, rhs.v, eps)
                    && lhs.page == rhs.page && lhs.pixelsWide == rhs.pixelsWide && lhs.pixelsHigh == rhs.pixelsHigh && lhs.brightness == rhs.brightness
                    && lhs.contrast == rhs.contrast && lhs.fade == rhs.fade && (lhs.clip.on == rhs.clip.on || !lhs.clip.isSet())
                    && std::ranges::equal(lhs.clip.outline, rhs.clip.outline, [eps](const Vec2& p, const Vec2& q) { return samePoint(p, q, eps); });
            } else if constexpr (std::is_same_v<T, core::geometry::Region>) {
                return std::ranges::equal(lhs.loops, rhs.loops, [eps](const auto& p, const auto& q) { return sameGeometry(p, q, eps); });
            } else if constexpr (std::is_same_v<T, core::geometry::Hatch>) {
                if (lhs.gradient != rhs.gradient || lhs.loops.size() != rhs.loops.size() || lhs.pattern.name != rhs.pattern.name
                    || lhs.pattern.lines.size() != rhs.pattern.lines.size() || !isClose(lhs.scale, rhs.scale, eps)
                    || !isClose(lhs.rotation.radians(), rhs.rotation.radians(), eps)) {
                    return false;
                }
                for (std::size_t i = 0; i < lhs.loops.size(); ++i) {
                    if (!sameGeometry(lhs.loops[i], rhs.loops[i], eps)) {
                        return false;
                    }
                }
                // DXF merges the origin into the pattern, so compare what is drawn.
                const auto lines = lhs.patternLines(10'000);
                const auto others = rhs.patternLines(10'000);
                if (!lines || !others || lines->size() != others->size()) {
                    return false;
                }
                for (std::size_t i = 0; i < lines->size(); ++i) {
                    if (!samePoint((*lines)[i].start, (*others)[i].start, 1e-6)
                        || !samePoint((*lines)[i].end, (*others)[i].end, 1e-6)) {
                        return false;
                    }
                }
                return true;
            } else if constexpr (std::is_same_v<T, core::model::SheetView>) {
                return samePoint(lhs.center, rhs.center, eps) && samePoint(lhs.viewCenter, rhs.viewCenter, eps)
                    && isClose(lhs.width, rhs.width, eps) && isClose(lhs.height, rhs.height, eps)
                    && isClose(lhs.scale, rhs.scale, eps);
            } else if constexpr (std::is_same_v<T, core::model::Insert>) {
                return lhs.blockName() == rhs.blockName()
                    && samePoint(lhs.position, rhs.position, eps) && isClose(lhs.scaleX, rhs.scaleX, eps)
                    && isClose(lhs.scaleY, rhs.scaleY, eps) && isClose(lhs.rotation.radians(), rhs.rotation.radians(), eps)
                    && lhs.attributes == rhs.attributes;
            } else if constexpr (std::is_same_v<T, core::geometry::Text>) {
                return samePoint(lhs.position, rhs.position, eps) && isClose(lhs.height, rhs.height, eps)
                    && isClose(lhs.rotation.radians(), rhs.rotation.radians(), eps) && lhs.content == rhs.content
                    && lhs.alignH == rhs.alignH && lhs.alignV == rhs.alignV && lhs.style == rhs.style
                    && isClose(lhs.shownWidthFactor(), rhs.shownWidthFactor(), eps)
                    && isClose(lhs.shownOblique().radians(), rhs.shownOblique().radians(), eps)
                    && lhs.attribute == rhs.attribute && lhs.runs == rhs.runs && lhs.paragraphs == rhs.paragraphs
                    && isClose(lhs.columnWidth, rhs.columnWidth, eps) && isClose(lhs.spacingFactor, rhs.spacingFactor, eps);
            } else if constexpr (std::is_same_v<T, core::model::Multiline>) {
                return lhs.closed == rhs.closed && std::ranges::equal(lhs.points, rhs.points, [&](const auto& p, const auto& q) {
                           return samePoint(p, q, eps);
                       })
                    && isClose(lhs.scale, rhs.scale, eps) && lhs.align == rhs.align && lhs.style == rhs.style
                    && lhs.cuts.size() == rhs.cuts.size();
            } else {
                if (lhs.closed != rhs.closed || lhs.vertices.size() != rhs.vertices.size()) {
                    return false;
                }
                for (std::size_t i = 0; i < lhs.vertices.size(); ++i) {
                    if (!samePoint(lhs.vertices[i].position, rhs.vertices[i].position, eps)
                        || !isClose(lhs.vertices[i].bulge, rhs.vertices[i].bulge, eps)
                        || !isClose(lhs.vertices[i].startWidth, rhs.vertices[i].startWidth, eps)
                        || !isClose(lhs.vertices[i].endWidth, rhs.vertices[i].endWidth, eps)) {
                        return false;
                    }
                }
                return true;
            }
        },
        a
    );
}

/// Entities in order, with their looks; ids are compared only when asked.
inline void requireSameEntities(
    const Document& expected, const std::vector<Entity>& expectedEntities,
    const Document& actual, const std::vector<Entity>& actualEntities, bool compareIds, double eps
) {
    REQUIRE(actualEntities.size() == expectedEntities.size());
    for (std::size_t i = 0; i < expectedEntities.size(); ++i) {
        const Entity& e = expectedEntities[i];
        const Entity& a = actualEntities[i];
        INFO("entity #" << i);
        CHECK(sameGeometry(e.geometry, a.geometry, eps));
        CHECK(a.color == e.color);
        CHECK(a.linetype.isByLayer() == e.linetype.isByLayer());
        CHECK(actual.resolveEntityLinetype(a).name == expected.resolveEntityLinetype(e).name);
        CHECK(a.lineweight == e.lineweight);
        CHECK(isClose(a.linetypeScale, e.linetypeScale));
        CHECK(actual.findLayer(a.layerId)->name == expected.findLayer(e.layerId)->name);
        if (compareIds) {
            CHECK(a.id == e.id);
        }
    }
}

/// Layers by name, entities in order; ids are compared only when asked
/// (DXF does not keep them).
inline void requireSameDrawing(const Document& expected, const Document& actual, bool compareIds, double eps) {
    // DXF keeps the order of drawing, not that of ids, and only within a sheet.
    const auto drawn = [](std::vector<Entity> entities) {
        std::ranges::sort(entities, core::model::isDrawnBefore);
        return entities;
    };
    REQUIRE(actual.layers().size() == expected.layers().size());
    for (const Layer& layer : expected.layers()) {
        const Layer* other = actual.findLayerByName(layer.name);
        REQUIRE(other != nullptr);
        CHECK(other->color.r == layer.color.r);
        CHECK(other->color.g == layer.color.g);
        CHECK(other->color.b == layer.color.b);
        CHECK(other->visible == layer.visible);
        CHECK(other->frozen == layer.frozen);
        CHECK(other->locked == layer.locked);
        CHECK(actual.findLinetype(other->linetype)->name == expected.findLinetype(layer.linetype)->name);
        CHECK(other->lineweight == layer.lineweight);
        if (compareIds) {
            CHECK(other->id == layer.id);
        }
    }

    for (const auto& linetype : expected.linetypes()) {
        INFO(linetype.name);
        const auto* other = actual.findLinetypeByName(linetype.name);
        REQUIRE(other != nullptr);
        CHECK(samePattern(other->pattern, linetype.pattern, eps));
    }
    CHECK(actual.units().zeroDirection == expected.units().zeroDirection);
    CHECK(actual.units() == expected.units());
    const auto& settings = expected.lineSettings();
    CHECK(actual.lineSettings().lineweight == settings.lineweight);
    CHECK(actual.lineSettings().linetype.isByLayer() == settings.linetype.isByLayer());
    CHECK(isClose(actual.lineSettings().linetypeScale, settings.linetypeScale));
    CHECK(actual.currentTextStyle() == expected.currentTextStyle());
    for (const auto& style : expected.textStyles().styles) {
        INFO(style.name);
        const auto* other = actual.findTextStyle(style.name);
        REQUIRE(other != nullptr);
        CHECK(*other == style);
    }
    CHECK(actual.currentDimensionStyle() == expected.currentDimensionStyle());
    for (const auto& style : expected.dimensionStyles().styles) {
        INFO(style.name);
        const auto* other = actual.findDimensionStyle(style.name);
        REQUIRE(other != nullptr);
        CHECK(*other == style);
    }
    CHECK(actual.currentLeaderStyle() == expected.currentLeaderStyle());
    for (const auto& style : expected.leaderStyles().styles) {
        INFO(style.name);
        const auto* other = actual.findLeaderStyle(style.name);
        REQUIRE(other != nullptr);
        CHECK(*other == style);
    }
    CHECK(actual.leaderStyles().styles.size() == expected.leaderStyles().styles.size());
    CHECK(actual.dimensionStyles().styles.size() == expected.dimensionStyles().styles.size());
    CHECK(actual.pointStyle() == expected.pointStyle());
    // DXF adds those of the viewports.
    CHECK((!compareIds || actual.scales().size() == expected.scales().size()));
    for (const double scale : expected.scales()) {
        CHECK(std::ranges::any_of(actual.scales(), [&](double s) { return core::geometry::isSameScale(s, scale); }));
    }

    REQUIRE(actual.blocks().size() == expected.blocks().size());
    for (const auto& block : expected.blocks()) {
        INFO(block->name);
        const auto other = actual.findBlock(block->name);
        REQUIRE(other != nullptr);
        CHECK(samePoint(other->base, block->base, eps));
        requireSameEntities(expected, drawn(block->entities), actual, drawn(other->entities), compareIds, eps);
    }
    REQUIRE(actual.layouts().size() == expected.layouts().size());
    REQUIRE(actual.entityCount() == expected.entityCount());
    const auto inSpace = [&](const Document& doc, core::model::SpaceId space) {
        std::vector<Entity> found;
        std::ranges::copy_if(doc.entities(), std::back_inserter(found), [&](const Entity& e) { return e.space == space; });
        return drawn(std::move(found));
    };
    const auto model = core::model::SpaceId::model();
    requireSameEntities(expected, inSpace(expected, model), actual, inSpace(actual, model), compareIds, eps);
    for (std::size_t i = 0; i < expected.layouts().size(); ++i) {
        const auto& layout = expected.layouts()[i];
        const auto& other = actual.layouts()[i];
        INFO(layout.name);
        CHECK(other.name == layout.name);
        CHECK(isClose(other.width, layout.width, eps));
        CHECK(isClose(other.height, layout.height, eps));
        CHECK(other.monochrome == layout.monochrome);
        requireSameEntities(expected, inSpace(expected, layout.id), actual, inSpace(actual, other.id), compareIds, eps);
    }
}

/// Every entity type, an explicit colour, layer flags, Polish characters,
/// and a hole in the entity ids.
inline Document makeSampleDrawing() {
    Document doc;
    const auto axes = doc.addLayer("Osie żółte", ColorRgb{255, 200, 0});
    auto frozen = *doc.findLayer(doc.addLayer("Ukryta", ColorRgb{10, 20, 30}));
    frozen.visible = false;
    frozen.frozen = true;
    frozen.locked = true;
    frozen.linetype = doc.defineLinetype("GRANICA_ż", "Granica działki", {10.0, -2.0, 0.0, -2.0});
    frozen.lineweight = core::model::Lineweight{70};
    REQUIRE(doc.updateLayer(frozen));

    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{100.25, -3.125}});
    const auto gap = doc.addEntity(LineSegment{Vec2{1.0, 1.0}, Vec2{2.0, 2.0}});
    doc.addEntity(Circle{Vec2{50.0, 25.0}, 12.5}, axes);
    doc.addEntity(
        Arc{Vec2{-10.0, 5.0}, 7.0, Angle::fromDegrees(30.0), Angle::fromDegrees(300.0)},
        frozen.id,
        ColorRgb{0, 128, 255}
    );
    Polyline poly;
    poly.vertices = {
        PolylineVertex{Vec2{0.0, 0.0}, 0.0},
        PolylineVertex{Vec2{10.0, 0.0}, 0.5},
        PolylineVertex{Vec2{10.0, 10.0}, -0.25},
        PolylineVertex{Vec2{0.0, 10.0}, 0.0},
    };
    poly.closed = true;
    doc.addEntity(poly);
    doc.addEntity(LineSegment{Vec2{0.1, 0.2}, Vec2{0.30000000000000004, 1e-12}});
    using namespace core::geometry;
    doc.addEntity(Point{Vec2{-3.5, 8.25}});
    doc.addEntity(Ellipse{Vec2{20.0, 10.0}, Vec2{6.0, 2.0}, 0.4, Angle{}, Angle{}}, axes);
    doc.addEntity(Ellipse{Vec2{0.0, 40.0}, Vec2{0.0, 9.0}, 0.75, Angle::fromDegrees(20.0), Angle::fromDegrees(250.0)});
    doc.addEntity(Text{Vec2{5.0, 5.0}, 3.5, Angle::fromDegrees(30.0), "Zażółć gęślą jaźń 100%"});
    doc.addEntity(Text{Vec2{7.0, 5.0}, 2.5, Angle{}, "Ø20 ±0,1", TextAlignH::Right, TextAlignV::Middle});
    doc.addEntity(Text{
        Vec2{1.0, 90.0}, 5.0, Angle::fromDegrees(90.0), "Uwagi {1}:\nścieżka C:\\temp\n\nkoniec",
        TextAlignH::Center, TextAlignV::Top
    });
    REQUIRE(doc.removeEntity(gap).has_value());

    const auto center = doc.findLinetypeByName("CENTER")->id;
    doc.addEntity(
        LineSegment{Vec2{0.0, 0.0}, Vec2{9.0, 9.0}}, axes, std::nullopt, center,
        core::model::Lineweight::standard(), 0.125
    );
    doc.addEntity(
        Circle{Vec2{1.0, 1.0}, 3.0}, axes, std::nullopt, core::model::LinetypeId::continuous(),
        core::model::Lineweight{211}
    );
    doc.setLineSettings({center, core::model::Lineweight{35}, 2.5});
    doc.setUnits({core::model::LengthFormat::Architectural, 3, core::model::AngleFormat::Grads, 1, true, 33.5, 6});

    core::model::TextStyles textStyles;
    textStyles.styles[0].font = "Bahnschrift"; // not in any table of ours
    textStyles.styles.push_back(TextStyle{"Opis łączny", "ISOCPEUR", 3.5, 0.9, Angle::fromDegrees(15.0)});
    textStyles.styles.push_back(TextStyle{"Kreślarski", "RomanS", 0.0, 1.0, Angle::fromDegrees(-10.0)});
    textStyles.current = 1;
    doc.setTextStyles(textStyles);
    for (const char* content : {"jeden wiersz", "dwa\nwiersze"}) {
        Text styled{Vec2{-20.0, 60.0}, 2.5, Angle{}, content, TextAlignH::Left, TextAlignV::Top};
        styled.style = textStyles.styles[1];
        doc.addEntity(styled);
        styled.widthFactor = 0.75;
        styled.oblique = Angle::fromDegrees(-5.0);
        doc.addEntity(styled);
    }

    auto styles = doc.dimensionStyles();
    styles.styles[0].scale = 2.0;
    DimensionStyle building;
    building.name = "Budowlany łączny";
    building.textHeight = 3.5;
    building.arrow = DimensionArrow::Oblique;
    building.arrowSize = 1.5;
    building.decimals = 0;
    building.angleDecimals = 1;
    building.decimalSeparator = '.';
    building.trimZeros = false;
    building.lengthFactor = 0.1;
    building.textStyle = textStyles.styles[2];
    styles.styles.push_back(building);
    styles.current = 1;
    doc.setDimensionStyles(styles);

    Dimension d;
    d.first = {0.0, 0.0};
    d.second = {40.0, 30.0};
    d.linePoint = {10.0, 50.0};
    d.style = doc.dimensionStyles().styles[0];
    doc.addEntity(d, axes);
    d.kind = DimensionKind::Linear;
    d.rotation = Angle::fromDegrees(90.0);
    d.linePoint = {60.0, 10.0};
    d.text = "Ø<> H7 {x}";
    d.textShift = 7.5;
    d.style = building;
    doc.addEntity(d);
    d.kind = DimensionKind::Aligned;
    d.textShift = -4.0;
    d.rotation = {};
    doc.addEntity(d);
    d.text.clear();
    d.textShift.reset();
    d.kind = DimensionKind::Radius;
    d.placeLine({70.0, -20.0});
    doc.addEntity(d);
    d.kind = DimensionKind::Diameter;
    d.placeLine({20.0, 25.0});
    doc.addEntity(d);
    d.kind = DimensionKind::Angular;
    d.first = {30.0, 0.0};
    d.second = {0.0, 25.0};
    d.vertex = {-1.0, 2.0};
    d.linePoint = {-12.0, -14.0}; // the reflex side
    d.textShift = 6.0;
    doc.addEntity(d);

    // Leaders: with a text to the right, turned and to the left, and only an arrow.
    core::geometry::LeaderStyle notes;
    notes.name = "Uwagi łączne";
    notes.arrowSize = 0.0;
    notes.textHeight = 3.5;
    notes.textGap = 1.25;
    notes.scale = 2.0;
    notes.textStyle = textStyles.styles[2];
    doc.setLeaderStyles({{core::geometry::LeaderStyle{}, notes}, 1});
    doc.setPointStyle({core::model::PointStyle::kCircle + core::model::PointStyle::kPlus, 4.0});
    doc.setScales({2.0, 1.0, 0.04, 0.01, 1.0 / 75.0});
    core::geometry::Leader leader;
    leader.points = {{5.0, 5.0}, {12.0, 17.5}};
    leader.text = "Stal S235 śr. 20%\nmalować {2x}";
    leader.style = doc.leaderStyles().styles[0];
    doc.addEntity(leader, axes);
    leader.points = {{5.0, 5.0}, {-3.0, 9.0}, {-14.0, 2.0}};
    leader.text = "Uwaga";
    leader.rotation = Angle::fromDegrees(30.0);
    leader.style = notes;
    doc.addEntity(leader);
    leader.text.clear();
    leader.rotation = {};
    doc.addEntity(leader);

    core::model::TableStyles tableStyles;
    tableStyles.styles[0].titleHeight = 6.0;
    core::geometry::TableStyle parts;
    parts.name = "Wykaz ąę";
    parts.textStyle = textStyles.styles[2];
    parts.borders = core::geometry::TableBorders::Frame;
    parts.align = core::geometry::TextAlignH::Right;
    parts.decimals = 1;
    parts.decimalSeparator = '.';
    tableStyles.styles.push_back(parts);
    doc.setTableStyles(tableStyles);

    // Tables: a list with a title, and one without, turned.
    auto table = core::geometry::Table::make(3, 3, 25.0, 6.0);
    table.title = true;
    table.columns = {12.5, 40.0, 20.0};
    table.align = core::geometry::TextAlignH::Center;
    table.position = {200.0, 80.0};
    table.style = tableStyles.styles[0];
    table.cell(0, 0) = "Wykaz części";
    table.cell(1, 1) = "Śruba {M12} 50%%d z łbem sześciokątnym\ni nakrętką";
    table.cell(2, 0) = " 1 ";
    table.cell(2, 2) = std::string(300, 'x') + " ąę"; // longer than one piece of extended data
    doc.addEntity(table, axes, ColorRgb{10, 200, 30});
    table.title = false;
    table.header = true;
    table.scale = 1.5;
    table.align.reset();
    table.style = parts;
    table.cell(0, 2) = "=2*1.25";
    table.merge({1, 0, 2, 2});
    table.rotation = Angle::fromDegrees(30.0);
    table.cell(2, 2).clear();
    doc.addEntity(table);

    doc.addEntity(combined(std::vector{Polyline::makeRectangle({200.0, 0.0}, {260.0, 40.0})}, std::vector{Polyline::makeRectangle({210.0, 10.0}, {220.0, 20.0})}, RegionOperation::Subtract), axes);
    doc.addEntity(regionWithin(Polyline::makeRectangle({300.0, 0.0}, {310.0, 10.0})));
    doc.addEntity(core::geometry::ConstructionLine{{5.0, 5.0}, {0.6, 0.8}, false}, axes);
    doc.addEntity(core::geometry::ConstructionLine{{1.0, 2.0}, {0.0, -1.0}, true});
    Hatch hatch;
    hatch.loops = {Polyline::makeRectangle({0.0, 0.0}, {60.0, 40.0}), poly};
    for (auto& v : hatch.loops[1].vertices) {
        v.position += Vec2{20.0, 15.0};
    }
    hatch.pattern = *findHatchPattern("ANSI33");
    hatch.scale = 1.5;
    hatch.rotation = Angle::fromDegrees(20.0);
    hatch.origin = {1.0, 2.0};
    doc.addEntity(hatch, axes);
    hatch.pattern = {"WŁASNY", "", {HatchLine{Angle::fromDegrees(10.0), {1.0, 0.5}, {0.25, 4.0}, {3.0, -1.0, 0.0, -1.0}}}};
    doc.addEntity(hatch);
    hatch.pattern = *findHatchPattern("SOLID");
    hatch.scale = 1.0;
    hatch.rotation = {};
    doc.addEntity(hatch, axes, ColorRgb{200, 100, 50});
    hatch.gradient = HatchGradient{GradientShape::Hemispherical, {10, 20, 30}, {250, 200, 1}, false};
    hatch.rotation = Angle::fromDegrees(75.0);
    doc.addEntity(hatch);

    // Splines: through points, closed by control points, and a weighted one.
    const std::vector<Vec2> through{{0.0, 0.0}, {10.5, 8.0}, {22.0, 3.25}, {30.0, 12.0}};
    doc.addEntity(*core::geometry::Spline::throughPoints(through, false), axes);
    doc.addEntity(*core::geometry::Spline::throughPoints(through, true));
    doc.addEntity(*core::geometry::Spline::fromControls(through, true));
    core::geometry::Spline quarter;
    quarter.degree = 2;
    quarter.controls = {{10.0, 0.0}, {10.0, 10.0}, {0.0, 10.0}};
    quarter.knots = {0.0, 0.0, 0.0, 1.0, 1.0, 1.0};
    quarter.weights = {1.0, 0.7071067811865476, 1.0};
    doc.addEntity(quarter);

    // Blocks: every kind of object, a nested block, looks taken from the insert.
    std::vector<Entity> contents = doc.entities();
    contents[0].layerId = core::model::LayerId{1};
    contents[0].color = ColorRgb::fromByBlock();
    const auto everything = core::model::makeBlock("Złącze śrubowe", {1.5, -2.0}, contents);
    REQUIRE(doc.defineBlock(everything));
    Entity nested;
    nested.geometry = core::model::Insert{everything, {5.0, 6.0}, 0.5, 0.5, Angle::fromDegrees(45.0)};
    Entity line;
    line.geometry = LineSegment{Vec2{0.0, 0.0}, Vec2{1.0, 0.0}};
    line.layerId = axes;
    line.linetypeScale = 3.0;
    REQUIRE(doc.defineBlock(core::model::makeBlock("PARA", {}, {line, nested})));
    doc.addEntity(core::model::Insert{doc.findBlock("PARA"), {-50.0, 20.0}, 2.0, -1.5, Angle::fromDegrees(30.0)}, axes);
    doc.addEntity(core::model::Insert{everything, {0.0, 0.0}, 1.0, 1.0, {}}, axes, ColorRgb{255, 0, 0});

    // Attributes: shown, hidden, empty; in the model, in a block and on a sheet.
    Text number{Vec2{0.0, 1.0}, 2.5, Angle::fromDegrees(10.0), "NUMER", TextAlignH::Center, TextAlignV::Middle};
    number.attribute = AttributeDefinition{"Numer pomieszczenia, 100%%:", " domyślny ", false};
    Text price{Vec2{3.0, -4.0}, 1.5, Angle{}, "CENA_zł"};
    price.style = textStyles.styles[1];
    price.attribute = AttributeDefinition{"", "", true};
    std::vector<Entity> labelled(3);
    labelled[0].geometry = Circle{Vec2{0.0, 0.0}, 5.0};
    labelled[1].geometry = number;
    labelled[2].geometry = price;
    labelled[2].color = ColorRgb{255, 0, 0};
    for (auto& e : labelled) {
        e.layerId = axes;
    }
    const auto label = core::model::makeBlock("Metka", {1.0, 0.0}, labelled);
    REQUIRE(doc.defineBlock(label));
    const auto labelAt = [&](Vec2 at, const char* first, const char* second) {
        return core::model::Insert{label, at, 2.0, -2.0, Angle::fromDegrees(90.0), {{"NUMER", first}, {"CENA_zł", second}}};
    };
    doc.addEntity(labelAt({70.0, 70.0}, "1.12 Kuchnia Ø5 %%", "15,50"), axes, ColorRgb{0, 0, 255});
    doc.addEntity(LineSegment{Vec2{0.0, 70.0}, Vec2{1.0, 70.0}}, axes, std::nullopt, center, {}, 0.5);
    Entity inside;
    inside.geometry = labelAt({0.0, 0.0}, "", "x");
    inside.layerId = axes;
    REQUIRE(doc.defineBlock(core::model::makeBlock("Dwie metki", {}, {inside, line})));

    doc.setActiveLayerId(axes);
    doc.setActiveColor(ColorRgb{12, 34, 56});
    auto plan = doc.makeLayout();
    plan.name = "Rzut żółty";
    plan.width = 420.0;
    plan.height = 297.0;
    plan.monochrome = true;
    auto details = plan;
    details.id.value += 1;
    details.name = "Szczegóły";
    details.width = 210.0;
    details.monochrome = false;
    doc.setLayouts({plan, details});
    doc.setCurrentSpace(details.id);
    doc.addEntity(core::model::SheetView{Vec2{100.0, 150.0}, 180.0, 200.0, Vec2{50.0, 25.0}, 0.02}, axes);
    doc.addEntity(Text{Vec2{20.0, 20.0}, 5.0, Angle{}, "Szczegół A"});
    doc.addEntity(labelAt({30.0, 40.0}, "na arkuszu", ""), axes);
    doc.setCurrentSpace(plan.id);
    doc.addEntity(LineSegment{Vec2{10.0, 10.0}, Vec2{410.0, 10.0}});
    doc.addEntity(labelAt({35.0, 45.0}, "na pierwszym", "2"), axes);
    doc.addEntity(core::model::SheetView{Vec2{120.0, 150.0}, 200.0, 250.0, Vec2{-7.5, 3.0}, 2.0});
    doc.addEntity(core::model::SheetView{Vec2{320.0, 150.0}, 100.0, 90.0, Vec2{0.0, 40.0}, 1.0 / 3.0});
    doc.setCurrentSpace(core::model::SpaceId::model());
    doc.addEntity(Circle{Vec2{1.0, 2.0}, 3.0});
    return doc;
}

} // namespace pongocad::test
