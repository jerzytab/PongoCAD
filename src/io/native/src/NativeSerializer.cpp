#include <pongocad/io/native/NativeSerializer.hpp>

#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/WidePolyline.hpp>
#include <pongocad/core/model/BlockTies.hpp>
#include <pongocad/core/model/Fields.hpp>
#include <pongocad/core/model/Groups.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/References.hpp>

#include "NativeJson.hpp"
#include "Said.hpp"

#include <QByteArray>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QSaveFile>
#include <QString>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::io::native {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

// ---------------------------------------------------------------------------
// Writing
// ---------------------------------------------------------------------------

QString qstr(std::string_view text) {
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

// Ids fit in 53 bits long before they would ever be exhausted; JSON numbers
// are doubles, so store them as such.
QJsonValue idValue(std::uint64_t id) {
    return QJsonValue{static_cast<double>(id)};
}

QJsonArray point(const geo::Vec2& p) {
    return QJsonArray{p.x, p.y};
}

QJsonValue color(const model::ColorRgb& c) {
    if (c.byBlock) {
        return QStringLiteral("byblock");
    }
    if (c.byLayer) {
        return QStringLiteral("bylayer");
    }
    return QJsonObject{{"r", c.r}, {"g", c.g}, {"b", c.b}};
}

// Indexed by the enum values.
constexpr std::array kAlignH{"left", "center", "right"};
constexpr std::array kAlignV{"baseline", "bottom", "middle", "top"};
constexpr std::array kTextSides{"left", "center", "right", "justify"};
constexpr std::array kTextLists{"none", "bullet", "number", "lower", "upper"};
constexpr std::array kDimensionKinds{"linear", "aligned", "radius", "diameter", "angular", "arc_length", "ordinate", "jogged_radius"};
constexpr std::array kGradientShapes{"linear", "cylinder", "spherical", "hemispherical", "curved"};
constexpr std::array kDimensionArrows{"closed_filled", "oblique"};
constexpr std::array kTableBorders{"all", "frame", "none"};
constexpr std::array kSignNames{"symbol", "line", "area", "area_along", "slope", "opening", "area_corners"};

constexpr std::array kFieldKinds{
    "date", "save_date", "file_name", "file_path", "title", "author", "notes", "sheet_name", "sheet_number", "sheet_count", "object"
};
constexpr std::array kObjectValues{"area", "length", "radius", "diameter", "x", "y", "layer", "data"};

QJsonObject fieldObject(const geo::TextField& field) {
    QJsonObject out{{"kind", QLatin1String{kFieldKinds[static_cast<std::size_t>(field.kind)]}}};
    if (!field.format.empty()) {
        out.insert(QStringLiteral("format"), qstr(field.format));
    }
    if (!field.extension) {
        out.insert(QStringLiteral("extension"), false);
    }
    if (field.kind == geo::TextFieldKind::Object) {
        out.insert(QStringLiteral("object"), idValue(field.object));
        out.insert(QStringLiteral("value"), QLatin1String{kObjectValues[static_cast<std::size_t>(field.value)]});
        out.insert(QStringLiteral("factor"), field.factor);
        if (field.value == geo::TextObjectValue::Data) {
            out.insert(QStringLiteral("data_set"), qstr(field.dataSet));
            out.insert(QStringLiteral("data_field"), qstr(field.dataField));
        }
        if (field.decimals) {
            out.insert(QStringLiteral("decimals"), *field.decimals);
        }
    }
    return out;
}

struct TextLineField {
    const char* key;
    bool geo::TextFormat::*member;
};
constexpr std::array kTextLines = std::to_array<TextLineField>({
    {"bold", &geo::TextFormat::bold},
    {"italic", &geo::TextFormat::italic},
    {"underline", &geo::TextFormat::underline},
    {"overline", &geo::TextFormat::overline},
    {"strikethrough", &geo::TextFormat::strikethrough},
});

/// Parts of a text with a format of their own; places count bytes of UTF-8.
QJsonArray runsArray(const geo::Text& text) {
    QJsonArray out;
    for (const auto& [from, to, format] : text.runs) {
        QJsonObject object{{"from", static_cast<qint64>(from)}, {"to", static_cast<qint64>(to)}};
        for (const auto& [key, member] : kTextLines) {
            if (format.*member) {
                object.insert(QLatin1String{key}, true);
            }
        }
        if (format.script != geo::TextScript::None) {
            const int script = format.script == geo::TextScript::Super ? 1 : format.script == geo::TextScript::Sub ? -1 : 2;
            object.insert(QStringLiteral("script"), script);
        }
        if (format.font) {
            object.insert(QStringLiteral("font"), qstr(*format.font));
        }
        if (!geo::isClose(format.heightFactor, 1.0)) {
            object.insert(QStringLiteral("height_factor"), format.heightFactor);
        }
        if (format.color) {
            object.insert(QStringLiteral("color"), color(model::ColorRgb{format.color->r, format.color->g, format.color->b}));
        }
        if (format.widthFactor) {
            object.insert(QStringLiteral("width_factor"), *format.widthFactor);
        }
        if (format.oblique) {
            object.insert(QStringLiteral("oblique_rad"), format.oblique->radians());
        }
        if (!geo::isClose(format.tracking, 1.0)) {
            object.insert(QStringLiteral("tracking"), format.tracking);
        }
        if (format.field) { // since schema 48
            object.insert(QStringLiteral("field"), fieldObject(*format.field));
        }
        out.append(object);
    }
    return out;
}

/// Formats of paragraphs, in order; the missing last ones are plain.
QJsonArray paragraphsArray(const geo::Text& text) {
    QJsonArray out;
    for (const auto& [side, list, indent] : text.paragraphs) {
        QJsonObject object;
        if (side) {
            object.insert(QStringLiteral("side"), QLatin1String{kTextSides[static_cast<std::size_t>(*side)]});
        }
        if (list != geo::TextList::None) {
            object.insert(QStringLiteral("list"), QLatin1String{kTextLists[static_cast<std::size_t>(list)]});
            object.insert(QStringLiteral("indent"), indent);
        }
        out.append(object);
    }
    return out;
}

QJsonArray verticesArray(const geo::Polyline& polyline) {
    QJsonArray vertices;
    for (const auto& v : polyline.vertices) {
        QJsonObject vertex{{"position", point(v.position)}, {"bulge", v.bulge}};
        if (v.startWidth > 0.0 || v.endWidth > 0.0) { // since schema 51
            vertex.insert(QStringLiteral("widths"), QJsonArray{v.startWidth, v.endWidth});
        }
        vertices.append(vertex);
    }
    return vertices;
}

QJsonArray loopsArray(const std::vector<geo::Polyline>& lines) {
    QJsonArray loops;
    for (const auto& loop : lines) {
        loops.append(QJsonObject{{"closed", true}, {"vertices", verticesArray(loop)}});
    }
    return loops;
}

bool hasVertex(geo::DimensionKind kind) {
    return kind >= geo::DimensionKind::Angular;
}

QJsonObject hatchObject(const geo::Hatch& g) {
    // The lines are kept, not only the name: the pattern may come from a DXF.
    QJsonArray lines;
    for (const auto& line : g.pattern.lines) {
        QJsonArray dashes;
        for (const double dash : line.dashes) {
            dashes.append(dash);
        }
        lines.append(QJsonObject{
            {"angle_rad", line.angle.radians()},
            {"base", point(line.base)},
            {"offset", point(line.offset)},
            {"dashes", dashes},
        });
    }
    QJsonObject object{
        {"type", "hatch"},
        {"loops", loopsArray(g.loops)},
        {"pattern", qstr(g.pattern.name)},
        {"pattern_lines", lines},
        {"scale", g.scale},
        {"rotation_rad", g.rotation.radians()},
        {"origin", point(g.origin)},
    };
    if (g.cover) {
        object.insert("cover", true);
    }
    if (g.gradient) {
        const auto rgb = [](const geo::Rgb& c) { return color(model::ColorRgb{c.r, c.g, c.b}); };
        object.insert("gradient", QJsonObject{
            {"shape", kGradientShapes[static_cast<std::size_t>(g.gradient->shape)]},
            {"first", QJsonObject{{"color", rgb(g.gradient->first)}}},
            {"second", QJsonObject{{"color", rgb(g.gradient->second)}}},
            {"centered", g.gradient->centered},
        });
    }
    return object;
}

QJsonObject splineObject(const geo::Spline& g) {
    const auto points = [](const std::vector<geo::Vec2>& list) {
        QJsonArray out;
        for (const auto& p : list) {
            out.append(point(p));
        }
        return out;
    };
    const auto numbers = [](const std::vector<double>& list) {
        QJsonArray out;
        for (const double v : list) {
            out.append(v);
        }
        return out;
    };
    QJsonObject object{
        {"type", "spline"},
        {"closed", g.closed},
        {"degree", g.degree},
        {"controls", points(g.controls)},
        {"knots", numbers(g.knots)},
    };
    if (!g.weights.empty()) {
        object.insert("weights", numbers(g.weights));
    }
    if (!g.fitPoints.empty()) {
        object.insert("fit_points", points(g.fitPoints));
    }
    return object;
}

QJsonArray pointList(const std::vector<geo::Vec2>& points) {
    QJsonArray out;
    std::ranges::for_each(points, [&](const geo::Vec2& p) { out.append(point(p)); });
    return out;
}

/// In the order of model::MultilineAlign.
constexpr std::array<std::string_view, 3> kMultilineAlign{"top", "zero", "bottom"};

QJsonObject multilineObject(const model::Multiline& g) {
    const auto align = kMultilineAlign[static_cast<std::size_t>(g.align)];
    QJsonObject object{
        {"type", "multiline"},
        {"points", pointList(g.points)},
        {"scale", g.scale},
        {"align", QLatin1String{align.data(), static_cast<qsizetype>(align.size())}},
        {"style", qstr(g.style.name)},
    };
    if (g.closed) {
        object.insert("closed", true);
    }
    if (!g.startCap) {
        object.insert("start_cap", false);
    }
    if (!g.endCap) {
        object.insert("end_cap", false);
    }
    QJsonArray cuts;
    for (const auto& cut : g.cuts) {
        QJsonObject one{{"segment", static_cast<int>(cut.segment)}, {"line", static_cast<int>(cut.element)}, {"from", cut.from}};
        if (cut.to) {
            one.insert("to", *cut.to);
        }
        cuts.append(one);
    }
    if (!cuts.isEmpty()) {
        object.insert("cuts", cuts);
    }
    return object;
}

void insertClip(QJsonObject& object, const model::InsertClip& clip) {
    if (clip.isSet()) {
        object.insert("clip", pointList(clip.outline));
        object.insert("clip_on", clip.on);
    }
}

QJsonObject geometryObject(const model::EntityGeometry& geometry) {
    return std::visit(
        [](const auto& g) -> QJsonObject {
            using T = std::decay_t<decltype(g)>;
            if constexpr (std::is_same_v<T, geo::LineSegment>) {
                return {{"type", "line"}, {"start", point(g.start)}, {"end", point(g.end)}};
            } else if constexpr (std::is_same_v<T, geo::Circle>) {
                return {{"type", "circle"}, {"center", point(g.center)}, {"radius", g.radius}};
            } else if constexpr (std::is_same_v<T, geo::Arc>) {
                return {
                    {"type", "arc"},
                    {"center", point(g.center)},
                    {"radius", g.radius},
                    {"start_angle_rad", g.startAngle.radians()},
                    {"end_angle_rad", g.endAngle.radians()},
                };
            } else if constexpr (std::is_same_v<T, geo::Polyline>) {
                return {{"type", "polyline"}, {"closed", g.closed}, {"vertices", verticesArray(g)}};
            } else if constexpr (std::is_same_v<T, geo::Point>) {
                return {{"type", "point"}, {"position", point(g.position)}};
            } else if constexpr (std::is_same_v<T, geo::ConstructionLine>) {
                return {{"type", g.ray ? "ray" : "xline"}, {"base", point(g.base)}, {"direction", point(g.direction)}};
            } else if constexpr (std::is_same_v<T, geo::Ellipse>) {
                return {
                    {"type", "ellipse"},
                    {"center", point(g.center)},
                    {"major_axis", point(g.majorAxis)},
                    {"ratio", g.ratio},
                    {"start_param_rad", g.startParam.radians()},
                    {"end_param_rad", g.endParam.radians()},
                };
            } else if constexpr (std::is_same_v<T, geo::Spline>) {
                return splineObject(g);
            } else if constexpr (std::is_same_v<T, geo::Region>) {
                return {{"type", "region"}, {"loops", loopsArray(g.loops)}};
            } else if constexpr (std::is_same_v<T, geo::Hatch>) {
                return hatchObject(g);
            } else if constexpr (std::is_same_v<T, geo::Dimension>) {
                QJsonObject object{
                    {"type", "dimension"},
                    {"kind", QLatin1String{kDimensionKinds[static_cast<std::size_t>(g.kind)]}},
                    {"first", point(g.first)},
                    {"second", point(g.second)},
                    {"line_point", point(g.linePoint)},
                    {"style", qstr(g.style.name)},
                };
                if (g.kind == geo::DimensionKind::Linear || g.kind == geo::DimensionKind::Ordinate) {
                    object.insert("rotation_rad", g.rotation.radians());
                }
                if (hasVertex(g.kind)) {
                    object.insert("vertex", point(g.vertex));
                }
                if (g.kind == geo::DimensionKind::JoggedRadius) {
                    object.insert("jog", g.jog);
                }
                if (!g.text.empty()) {
                    object.insert("text", qstr(g.text));
                }
                if (g.textShift) {
                    object.insert("text_shift", *g.textShift);
                }
                if (g.textAngle) {
                    object.insert("text_angle_rad", g.textAngle->radians());
                }
                if (g.slant.radians() != 0.0) {
                    object.insert("slant_rad", g.slant.radians());
                }
                if (!g.breaks.empty()) {
                    QJsonArray gaps;
                    for (const auto& gap : g.breaks) {
                        gaps.append(QJsonObject{{"from", point(gap.start)}, {"to", point(gap.end)}});
                    }
                    object.insert("breaks", gaps);
                }
                if (!geo::isClose(g.viewFactor, 1.0)) {
                    object.insert("view_factor", g.viewFactor);
                }
                if (g.level.radians() != 0.0) { // since schema 46
                    object.insert("level_rad", g.level.radians());
                }
                return object;
            } else if constexpr (std::is_same_v<T, geo::Leader>) {
                QJsonArray points;
                for (const auto& p : g.points) {
                    points.append(point(p));
                }
                QJsonObject object{
                    {"type", "leader"},
                    {"points", points},
                    {"text", qstr(g.text)},
                    {"rotation_rad", g.rotation.radians()},
                    {"style", qstr(g.style.name)},
                };
                if (!g.branches.empty()) { // since schema 58
                    QJsonArray branches;
                    for (const auto& branch : g.branches) {
                        branches.append(pointList(branch));
                    }
                    object.insert("branches", branches);
                }
                return object;
            } else if constexpr (std::is_same_v<T, model::Multiline>) { // since schema 59
                return multilineObject(g);
            } else if constexpr (std::is_same_v<T, geo::Table>) {
                QJsonArray columns;
                std::ranges::for_each(g.columns, [&](double size) { columns.append(size); });
                QJsonArray rows;
                std::ranges::for_each(g.rows, [&](double size) { rows.append(size); });
                QJsonArray cells;
                std::ranges::for_each(g.cells, [&](const std::string& cell) { cells.append(qstr(cell)); });
                QJsonArray merged;
                std::ranges::for_each(g.merged, [&](const geo::CellBlock& b) {
                    merged.append(QJsonArray{
                        static_cast<int>(b.row), static_cast<int>(b.column), static_cast<int>(b.rows), static_cast<int>(b.columns)
                    });
                });
                QJsonObject object{
                    {"type", "table"},
                    {"position", point(g.position)},
                    {"rotation_rad", g.rotation.radians()},
                    {"columns", columns},
                    {"rows", rows},
                    {"cells", cells},
                    {"title", g.title},
                    {"header", g.header},
                    {"merged", merged},
                    {"scale", g.scale},
                    {"style", qstr(g.style.name)},
                };
                if (!g.fields.empty()) { // since schema 48
                    QJsonArray fields;
                    for (const auto& [row, column, field] : g.fields) {
                        auto cell = fieldObject(field);
                        cell.insert(QStringLiteral("row"), static_cast<int>(row));
                        cell.insert(QStringLiteral("column"), static_cast<int>(column));
                        fields.append(cell);
                    }
                    object.insert(QStringLiteral("fields"), fields);
                }
                if (g.align) {
                    object[QLatin1String{"align_h"}] = QLatin1String{kAlignH[static_cast<std::size_t>(*g.align)]};
                }
                return object;
            } else if constexpr (std::is_same_v<T, model::RasterImage>) {
                QJsonObject object{
                    {"type", "image"}, {"pixels_wide", g.pixelsWide}, {"pixels_high", g.pixelsHigh},
                    {"position", point(g.position)}, {"bottom", point(g.u)}, {"side", point(g.v)},
                };
                for (const auto& [key, value, usual] : {std::tuple{"brightness", g.brightness, model::RasterImage::kNormal},
                                                        std::tuple{"contrast", g.contrast, model::RasterImage::kNormal},
                                                        std::tuple{"fade", g.fade, 0}}) {
                    if (value != usual) {
                        object.insert(QLatin1String{key}, value);
                    }
                }
                if (g.page > 0) { // since schema 65
                    object.insert("page", g.page);
                }
                if (!g.transparent) { // since schema 58
                    object.insert("opaque", true);
                }
                insertClip(object, g.clip);
                return object;
            } else if constexpr (std::is_same_v<T, model::SheetView>) {
                QJsonObject object{
                    {"type", "sheet_view"},
                    {"center", point(g.center)},
                    {"width", g.width},
                    {"height", g.height},
                    {"view_center", point(g.viewCenter)},
                    {"scale", g.scale},
                };
                if (!g.frozenLayers.empty()) {
                    QJsonArray frozen;
                    for (const auto layer : g.frozenLayers) {
                        frozen.append(idValue(layer.value));
                    }
                    object[QLatin1String{"frozen_layers"}] = frozen;
                }
                if (g.isClipped()) { // since schema 58
                    object.insert("clip", pointList(g.clip));
                }
                return object;
            } else if constexpr (std::is_same_v<T, model::Insert>) {
                QJsonObject object{
                    {"type", "insert"},
                    {"block", qstr(g.blockName())},
                    {"position", point(g.position)},
                    {"scale_x", g.scaleX},
                    {"scale_y", g.scaleY},
                    {"rotation_rad", g.rotation.radians()},
                };
                if (!g.attributes.empty()) {
                    QJsonArray attributes;
                    for (const auto& a : g.attributes) {
                        attributes.append(QJsonObject{{"tag", qstr(a.tag)}, {"value", qstr(a.value)}});
                    }
                    object.insert(QStringLiteral("attributes"), attributes);
                }
                if (g.block && g.block->original) {
                    QJsonArray values;
                    for (std::size_t i = 0; i < g.block->traits.behavior.parameters.size(); ++i) {
                        const auto value = model::parameterValue(*g.block, i);
                        QJsonObject own{{"name", qstr(g.block->traits.behavior.parameters[i].name)}, {"length", value.x}};
                        if (value.y != 0.0) {
                            own.insert("y", value.y);
                        }
                        values.append(own);
                    }
                    if (!values.isEmpty()) {
                        object.insert(QStringLiteral("lengths"), values);
                    }
                    if (g.block->look != 0) {
                        object.insert(QStringLiteral("look"), qstr(g.block->traits.behavior.looks.all[g.block->look].name));
                    }
                }
                insertClip(object, g.clip);
                return object;
            } else {
                static_assert(std::is_same_v<T, geo::Text>);
                QJsonObject object{
                    {"type", "text"},
                    {"position", point(g.position)},
                    {"height", g.height},
                    {"rotation_rad", g.rotation.radians()},
                    {"content", qstr(g.content)},
                    {"align_h", QLatin1String{kAlignH[static_cast<std::size_t>(g.alignH)]}},
                    {"align_v", QLatin1String{kAlignV[static_cast<std::size_t>(g.alignV)]}},
                    {"style", qstr(g.style.name)},
                };
                if (g.widthFactor) {
                    object.insert(QStringLiteral("width_factor"), *g.widthFactor);
                }
                if (g.oblique) {
                    object.insert(QStringLiteral("oblique_rad"), g.oblique->radians());
                }
                if (!g.runs.empty()) {
                    object.insert(QStringLiteral("runs"), runsArray(g));
                }
                if (!g.paragraphs.empty()) {
                    object.insert(QStringLiteral("paragraphs"), paragraphsArray(g));
                }
                if (g.columnWidth > 0.0) {
                    object.insert(QStringLiteral("column_width"), g.columnWidth);
                }
                if (!geo::isClose(g.spacingFactor, 1.0)) {
                    object.insert(QStringLiteral("spacing"), g.spacingFactor);
                }
                if (g.attribute) {
                    object.insert(QStringLiteral("attribute"), QJsonObject{
                        {"prompt", qstr(g.attribute->prompt)},
                        {"default", qstr(g.attribute->defaultValue)},
                        {"hidden", g.attribute->hidden},
                    });
                }
                return object;
            }
        },
        geometry
    );
}

// Line style fields are left out when they are "bylayer" / 1, which keeps
// ordinary drawings short; files older than schema 3 never have them.
void insertLineStyle(
    QJsonObject& object,
    const model::Document& document,
    model::LinetypeId linetype,
    model::Lineweight lineweight
) {
    if (const auto* definition = document.findLinetype(linetype)) {
        object.insert("linetype", qstr(definition->name));
    }
    if (lineweight == model::Lineweight::standard()) {
        object.insert("lineweight", QStringLiteral("default"));
    } else if (!lineweight.isByLayer()) {
        object.insert("lineweight", lineweight.hundredths);
    }
}

QJsonArray layerLooksArray(const model::Document& document, const std::vector<model::LayerLook>& looks) {
    QJsonArray out;
    for (const auto& look : looks) {
        QJsonObject object{{"layer", idValue(look.layer.value)}};
        if (look.color) {
            object.insert("color", color(*look.color));
        }
        insertLineStyle(object, document, look.linetype.value_or(model::LinetypeId::byLayer()), look.lineweight.value_or(model::Lineweight::byLayer()));
        out.append(object);
    }
    return out;
}

/// In the order of model::AnchorSpot.
constexpr std::array kSpots{"start", "end", "middle", "center", "vertex", "side", "quadrant", "place", "part", "crossing", "segment"};

QJsonObject linksObject(const model::Links& links) {
    QJsonObject object;
    if (std::ranges::any_of(links.points, [](const auto& a) { return a.has_value(); })) {
        QJsonArray points;
        for (const auto& anchor : links.points) {
            if (!anchor) {
                points.append(QJsonValue{});
                continue;
            }
            QJsonObject item{
                {"object", idValue(anchor->object.value)},
                {"spot", QLatin1String{kSpots[static_cast<std::size_t>(anchor->spot)]}},
                {"index", static_cast<double>(anchor->index)},
                {"count", static_cast<double>(anchor->count)},
            };
            if (anchor->other.isValid()) {
                item.insert("other", idValue(anchor->other.value));
            }
            if (anchor->backwards) {
                item.insert("backwards", true);
            }
            points.append(item);
        }
        object.insert("points", points);
    }
    if (links.through) {
        const auto& as = links.through->as;
        object.insert("through", QJsonObject{
            {"view", idValue(links.through->view.value)}, {"center", point(as.center)},
            {"view_center", point(as.viewCenter)}, {"scale", as.scale},
        });
    }
    if (links.slope) {
        object.insert("slope", QJsonObject{{"top", idValue(links.slope->top.value)}, {"foot", idValue(links.slope->foot.value)}});
    }
    // These three since schema 60.
    if (const auto& at = links.centred) {
        object.insert("centred", QJsonObject{{"round", idValue(at->round.value)}, {"radius", at->radius}, {"start", at->start}, {"end", at->end}});
    }
    if (links.frame.isValid()) {
        object.insert("frame", idValue(links.frame.value));
    }
    if (!links.crossed.empty()) {
        QJsonArray crossed;
        for (const auto id : links.crossed) {
            crossed.append(idValue(id.value));
        }
        object.insert("crossed", crossed);
    }
    if (!links.boundary.empty()) {
        QJsonArray boundary;
        for (const auto id : links.boundary) {
            boundary.append(idValue(id.value));
        }
        object.insert("boundary", boundary);
        object.insert("outlines", links.outlines);
        object.insert("reach", QJsonArray{links.reach.min.x, links.reach.min.y, links.reach.max.x, links.reach.max.y});
    }
    return object;
}

QString qpath(const std::filesystem::path& path) {
    return QString::fromStdU16String(path.generic_u16string());
}

/// A file the drawing only points at, also as seen from the folder of the
/// drawing, so that both can be moved together. A bare name is already that.
void insertFile(QJsonObject& object, const std::string& path, const std::filesystem::path& folder) {
    const auto file = qstr(path);
    object.insert("file", file);
    const std::filesystem::path whole{file.toStdU16String()};
    const auto beside = whole.is_relative() ? whole : folder.empty() ? std::filesystem::path{} : whole.lexically_relative(folder);
    if (!beside.empty()) { // on the same disk
        object.insert("file_beside", qpath(beside));
    }
}

std::string readFile(const QJsonObject& object, const std::filesystem::path& folder) {
    const auto file = object.value(QLatin1String{"file"}).toString();
    const auto beside = object.value(QLatin1String{"file_beside"}).toString();
    if (!file.isEmpty() && !folder.empty() && !beside.isEmpty()) {
        const auto moved = (folder / beside.toStdU16String()).lexically_normal();
        std::error_code ec; // when both are gone, the folder of the drawing is still the likelier one
        if (std::filesystem::exists(moved, ec) || !std::filesystem::exists(file.toStdU16String(), ec)) {
            return qpath(moved).toStdString();
        }
    }
    return file.toStdString();
}

QJsonObject entityObject(const model::Document& document, const model::Entity& entity, const std::filesystem::path& folder) {
    QJsonObject object = geometryObject(entity.geometry);
    if (const auto* view = std::get_if<model::SheetView>(&entity.geometry); view != nullptr && !view->looks.empty()) {
        object.insert("layer_looks", layerLooksArray(document, view->looks));
    }
    if (const auto* annotation = model::annotationOf(entity.geometry); annotation != nullptr && annotation->isOn()) {
        QJsonArray scales;
        for (const double scale : annotation->scales) {
            scales.append(scale);
        }
        object.insert("annotation", QJsonObject{{"scales", scales}, {"shown", annotation->shown}});
    }
    if (const auto* image = std::get_if<model::RasterImage>(&entity.geometry)) {
        insertFile(object, image->file, folder);
    }
    object.insert("id", idValue(entity.id.value));
    object.insert("layer", idValue(entity.layerId.value));
    object.insert("color", color(entity.color));
    insertLineStyle(object, document, entity.linetype, entity.lineweight);
    if (!geo::isClose(entity.linetypeScale, 1.0)) {
        object.insert("linetype_scale", entity.linetypeScale);
    }
    if (entity.links) {
        object.insert("links", linksObject(*entity.links));
    }
    if (entity.drawKey != 0) {
        object.insert("draw_key", idValue(entity.drawKey));
    }
    if (entity.ordered) {
        object.insert("ordered", true);
    }
    if (entity.hiddenIn != 0) {
        object.insert("hidden_in", static_cast<qint64>(entity.hiddenIn));
    }
    if (!entity.space.isModel()) {
        object.insert("space", idValue(entity.space.value));
    }
    if (entity.hyperlink) {
        QJsonObject link;
        for (const auto& [key, text] : {
                 std::pair{"address", &entity.hyperlink->address}, std::pair{"place", &entity.hyperlink->place},
                 std::pair{"description", &entity.hyperlink->description},
             }) {
            if (!text->empty()) {
                link.insert(QLatin1String{key}, QString::fromStdString(*text));
            }
        }
        object.insert("hyperlink", link);
    }
    if (entity.data) {
        QJsonObject sets;
        for (const auto& [name, values] : entity.data->sets) {
            QJsonObject set;
            for (const auto& [field, value] : values) {
                set.insert(QString::fromStdString(field), QString::fromStdString(value));
            }
            sets.insert(QString::fromStdString(name), set);
        }
        object.insert("data", sets);
    }
    return object;
}

constexpr std::array kParameterNames{"length", "turn", "flip", "place"};
constexpr std::array kActionNames{"stretch", "move", "array", "scale"};

/// What is said only of other things than lengths and stretches came with
/// schema 37.
/// Bits of the looks something does not work in; since schema 39.
void insertOff(QJsonObject& object, std::uint32_t looks) {
    if (looks != 0) {
        object.insert("off_in", static_cast<qint64>(looks));
    }
}

// Constraints and measures of blocks; since schema 43.
constexpr std::array kSpotNames{"curve", "start", "end", "middle", "centre"};
constexpr std::array kConstraintNames{
    "coincident", "collinear", "parallel", "perpendicular", "horizontal", "vertical", "tangent", "concentric", "equal", "fixed"
};
constexpr std::array kMeasureNames{"distance", "horizontal", "vertical", "radius", "diameter", "angle"};

QJsonArray placesArray(const std::vector<model::ConstraintPlace>& places) {
    QJsonArray out;
    for (const auto& place : places) {
        QJsonObject object{{"object", idValue(place.object.value)}, {"spot", kSpotNames[static_cast<std::size_t>(place.spot)]}};
        if (place.part != 0) {
            object.insert("side", static_cast<qint64>(place.part));
        }
        out.append(object);
    }
    return out;
}

bool hasParameters(const model::BlockBehavior& ties) noexcept {
    return !ties.parameters.empty() || !ties.variables.empty();
}

QJsonArray constraintsArray(const std::vector<model::BlockConstraint>& constraints) {
    QJsonArray out;
    for (const auto& c : constraints) {
        out.append(QJsonObject{{"kind", kConstraintNames[static_cast<std::size_t>(c.kind)]}, {"places", placesArray(c.places)}});
    }
    return out;
}

QJsonArray variablesArray(const std::vector<model::BlockVariable>& variables) {
    QJsonArray out;
    for (const auto& v : variables) {
        out.append(QJsonObject{{"name", qstr(v.name)}, {"formula", qstr(v.formula)}});
    }
    return out;
}

QJsonArray parametersArray(const std::vector<model::BlockParameter>& parameters) {
    QJsonArray out;
    for (const auto& p : parameters) {
        QJsonObject object{
            {"name", qstr(p.name)}, {"start", point(p.start)}, {"end", point(p.end)}, {"least", p.least},
            {"most", p.most}, {"step", p.step}, {"both_ways", p.bothWays},
        };
        if (p.kind != model::BlockParameterKind::Length) {
            object.insert("kind", kParameterNames[static_cast<std::size_t>(p.kind)]);
        }
        if (p.joined) {
            object.insert("joined", true);
        }
        if (p.measure) {
            object.insert("measure", kMeasureNames[static_cast<std::size_t>(p.measure->kind)]);
            object.insert("places", placesArray(p.measure->places));
        }
        if (!p.formula.empty()) { // since schema 44
            object.insert("formula", qstr(p.formula));
        }
        QJsonArray sizes;
        for (const double size : p.sizes) {
            sizes.append(size);
        }
        QJsonArray actions;
        for (const auto& a : p.actions) {
            QJsonObject action{{"factor", a.factor}, {"at_start", a.atStart}};
            if (!a.takesEverything()) {
                action.insert("min", point(a.frame.min));
                action.insert("max", point(a.frame.max));
            }
            if (a.kind != model::BlockActionKind::Stretch) {
                action.insert("kind", kActionNames[static_cast<std::size_t>(a.kind)]);
            }
            if (a.kind == model::BlockActionKind::Array) {
                action.insert("spacing", a.spacing);
            }
            if (a.base) { // since schema 40, as are scales
                action.insert("base", point(*a.base));
            }
            if (a.angle != 0.0) { // since schema 40
                action.insert("angle", a.angle);
            }
            if (!a.spared.empty()) { // since schema 40
                QJsonArray boxes;
                for (const auto& box : a.spared) {
                    boxes.append(QJsonObject{{"min", point(box.min)}, {"max", point(box.max)}});
                }
                action.insert("spared", boxes);
            }
            insertOff(action, a.offIn);
            actions.append(action);
        }
        object.insert("sizes", sizes);
        object.insert("stretches", actions);
        insertOff(object, p.offIn);
        out.append(object);
    }
    return out;
}

QJsonArray textsArray(const std::vector<std::string>& texts) {
    QJsonArray out;
    for (const auto& text : texts) {
        out.append(qstr(text));
    }
    return out;
}

QJsonArray choicesArray(const std::vector<model::BlockChoice>& choices) {
    QJsonArray out;
    for (const auto& choice : choices) {
        QJsonArray names;
        for (const auto& name : choice.parameters) {
            names.append(qstr(name));
        }
        QJsonArray rows;
        for (const auto& row : choice.rows) {
            QJsonArray values;
            for (const double value : row.values) {
                values.append(value);
            }
            QJsonObject line{{"name", qstr(row.name)}, {"values", values}};
            if (!choice.texts.empty()) {
                line.insert("texts", textsArray(row.texts));
            }
            if (row.look != 0) {
                line.insert("look", static_cast<qint64>(row.look));
            }
            rows.append(line);
        }
        QJsonObject object{{"name", qstr(choice.name)}, {"position", point(choice.position)}, {"parameters", names}, {"rows", rows}};
        if (!choice.texts.empty()) {
            object.insert("texts", textsArray(choice.texts));
        }
        insertOff(object, choice.offIn);
        out.append(object);
    }
    return out;
}

QJsonObject blockObject(const model::Document& document, const model::BlockDefinition& block, const std::filesystem::path& folder) {
    if (model::isReference(block)) {
        QJsonObject object{{"name", qstr(block.name)}, {"base", point(block.base)}, {"entities", QJsonArray{}}};
        insertFile(object, block.traits.file, folder);
        if (block.traits.insertUnit != 0) {
            object.insert("unit", block.traits.insertUnit);
        }
        return object;
    }
    QJsonArray entities;
    for (const auto& entity : block.entities) {
        entities.append(entityObject(document, entity, folder));
    }
    QJsonObject object{{"name", qstr(block.name)}, {"base", point(block.base)}, {"entities", entities}};
    if (const auto& traits = block.traits; traits != model::BlockTraits{}) {
        object.insert("description", qstr(traits.description));
        object.insert("unit", traits.insertUnit);
        object.insert("uniform_scale", traits.uniformScale);
        object.insert("explodable", traits.explodable);
        if (traits.sign != model::SignKind::Symbol) {
            object.insert("sign", kSignNames[static_cast<std::size_t>(traits.sign)]);
        }
        if (traits.annotative) {
            object.insert("annotative", true);
        }
        if (!traits.behavior.parameters.empty()) {
            object.insert("lengths", parametersArray(traits.behavior.parameters));
        }
        if (!traits.behavior.choices.empty()) {
            object.insert("choices", choicesArray(traits.behavior.choices));
        }
        if (const auto& looks = traits.behavior.looks; !looks.empty()) { // since schema 38
            QJsonArray all;
            for (const auto& look : looks.all) {
                all.append(QJsonObject{{"name", qstr(look.name)}, {"bit", static_cast<qint64>(look.bit)}});
            }
            object.insert("looks", QJsonObject{{"name", qstr(looks.name)}, {"position", point(looks.position)}, {"all", all}});
        }
        if (const auto& line = traits.behavior.alignment) { // since schema 40
            QJsonObject its{{"point", point(line->point)}, {"direction", point(line->direction)}};
            insertOff(its, line->offIn);
            object.insert("alignment", its);
        }
        if (!traits.behavior.constraints.empty()) {
            object.insert("constraints", constraintsArray(traits.behavior.constraints));
        }
        if (!traits.behavior.variables.empty()) { // since schema 44
            object.insert("variables", variablesArray(traits.behavior.variables));
        }
    }
    return object;
}

QJsonObject layerObject(const model::Document& document, const model::Layer& layer) {
    QJsonObject object{
        {"id", idValue(layer.id.value)},
        {"name", qstr(layer.name)},
        {"color", color(layer.color)},
        {"visible", layer.visible},
        {"frozen", layer.frozen},
        {"locked", layer.locked},
    };
    insertLineStyle(object, document, layer.linetype, layer.lineweight);
    if (!layer.printed) {
        object.insert("printed", false);
    }
    return object;
}

QJsonObject linetypeObject(const model::Linetype& linetype) {
    QJsonArray pattern;
    for (const double element : linetype.pattern.dashes) {
        pattern.append(element);
    }
    QJsonObject object{{"name", qstr(linetype.name)}, {"description", qstr(linetype.description)}, {"pattern", pattern}};
    if (!linetype.pattern.marks.empty()) {
        QJsonArray marks;
        for (const auto& mark : linetype.pattern.marks) {
            QJsonObject its{{"at", mark.at}, {"offset", mark.offset}};
            if (!mark.text.empty()) {
                its.insert("text", qstr(mark.text));
                its.insert("height", mark.height);
            } else {
                QJsonArray strokes;
                for (const auto& stroke : mark.strokes) {
                    QJsonArray line;
                    for (const auto& p : stroke) {
                        line.append(QJsonArray{p.x, p.y});
                    }
                    strokes.append(line);
                }
                its.insert("strokes", strokes);
                its.insert("filled", mark.filled);
            }
            marks.append(its);
        }
        object.insert("marks", marks);
        object.insert("from_ends", linetype.pattern.fromEnds);
    }
    return object;
}

QJsonObject textStyleObject(const geo::TextStyle& s) {
    QJsonObject object{
        {"name", qstr(s.name)},
        {"font", qstr(s.font)},
        {"fixed_height", s.fixedHeight},
        {"width_factor", s.widthFactor},
        {"oblique_rad", s.oblique.radians()},
    };
    if (s.annotative) {
        object.insert("annotative", true);
    }
    return object;
}

QJsonObject tableStyleObject(const geo::TableStyle& s) {
    return {
        {"name", qstr(s.name)},
        {"text_style", qstr(s.textStyle.name)},
        {"title_height", s.titleHeight},
        {"header_height", s.headerHeight},
        {"data_height", s.dataHeight},
        {"margin", s.margin},
        {"align_h", QLatin1String{kAlignH[static_cast<std::size_t>(s.align)]}},
        {"borders", QLatin1String{kTableBorders[static_cast<std::size_t>(s.borders)]}},
        {"decimals", s.decimals},
        {"decimal_separator", QString{QLatin1Char{s.decimalSeparator}}},
    };
}

QJsonObject dimensionStyleObject(const geo::DimensionStyle& s) {
    QJsonObject object{
        {"name", qstr(s.name)},
        {"text_height", s.textHeight},
        {"arrow_size", s.arrowSize},
        {"extension_offset", s.extensionOffset},
        {"extension_beyond", s.extensionBeyond},
        {"text_gap", s.textGap},
        {"baseline_spacing", s.baselineSpacing},
        {"scale", s.scale},
        {"length_factor", s.lengthFactor},
        {"decimals", s.decimals},
        {"angle_decimals", s.angleDecimals},
        {"decimal_separator", QString{QLatin1Char{s.decimalSeparator}}},
        {"trim_zeros", s.trimZeros},
        {"arrow", QLatin1String{kDimensionArrows[static_cast<std::size_t>(s.arrow)]}},
        {"text_style", qstr(s.textStyle.name)},
    };
    if (s.annotative) {
        object.insert("annotative", true);
    }
    return object;
}

QJsonObject capObject(const model::MultilineCap& cap) {
    return {{"line", cap.line}, {"outer_arc", cap.outerArc}, {"inner_arcs", cap.innerArcs}, {"angle", cap.angle}};
}

QJsonObject multilineStyleObject(const model::Document& document, const model::MultilineStyle& s) {
    QJsonArray elements;
    for (const auto& element : s.elements) {
        QJsonObject object{{"offset", element.offset}, {"color", color(element.color)}};
        insertLineStyle(object, document, element.linetype, model::Lineweight::byLayer());
        elements.append(object);
    }
    QJsonObject object{
        {"name", qstr(s.name)},        {"description", qstr(s.description)}, {"elements", elements},
        {"start", capObject(s.start)}, {"end", capObject(s.end)},            {"joints", s.joints},
    };
    if (s.fill) {
        object.insert("fill", color(*s.fill));
    }
    return object;
}

QJsonObject leaderStyleObject(const geo::LeaderStyle& s) {
    QJsonObject object{
        {"name", qstr(s.name)},
        {"arrow_size", s.arrowSize},
        {"text_height", s.textHeight},
        {"text_gap", s.textGap},
        {"scale", s.scale},
        {"text_style", qstr(s.textStyle.name)},
    };
    if (s.annotative) {
        object.insert("annotative", true);
    }
    return object;
}

// ---------------------------------------------------------------------------
// Reading. Every accessor reports the JSON path of what is wrong.
// ---------------------------------------------------------------------------

template <typename T>
using Result = std::expected<T, NativeError>;

std::unexpected<NativeError> fail(const QString& message) {
    return std::unexpected{NativeError{message.toStdString()}};
}

Result<QJsonValue> field(const QJsonObject& object, const char* key, const QString& where) {
    const auto it = object.find(QLatin1String{key});
    if (it == object.end()) {
        return fail(said("%1: missing field \"%2\"").arg(where, QLatin1String{key}));
    }
    return *it;
}

Result<double> number(const QJsonObject& object, const char* key, const QString& where) {
    auto value = field(object, key, where);
    if (!value) {
        return std::unexpected{value.error()};
    }
    if (!value->isDouble()) {
        return fail(said("%1: field \"%2\" is not a number").arg(where, QLatin1String{key}));
    }
    return value->toDouble();
}

constexpr double kIdLimit = 18446744073709551616.0; // 2^64

Result<std::uint64_t> id(const QJsonObject& object, const char* key, const QString& where) {
    auto value = number(object, key, where);
    if (!value) {
        return std::unexpected{value.error()};
    }
    if (*value < 1.0 || *value >= kIdLimit || *value != std::floor(*value)) {
        return fail(said("%1: invalid identifier \"%2\"").arg(where, QLatin1String{key}));
    }
    return static_cast<std::uint64_t>(*value);
}

Result<bool> boolean(const QJsonObject& object, const char* key, const QString& where) {
    auto value = field(object, key, where);
    if (!value) {
        return std::unexpected{value.error()};
    }
    if (!value->isBool()) {
        return fail(said("%1: field \"%2\" is not true or false").arg(where, QLatin1String{key}));
    }
    return value->toBool();
}

Result<geo::Vec2> readPoint(const QJsonObject& object, const char* key, const QString& where) {
    auto value = field(object, key, where);
    if (!value) {
        return std::unexpected{value.error()};
    }
    const QJsonArray array = value->toArray();
    if (!value->isArray() || array.size() != 2 || !array[0].isDouble() || !array[1].isDouble()) {
        return fail(said("%1: field \"%2\" is not a point [x, y]").arg(where, QLatin1String{key}));
    }
    return geo::Vec2{array[0].toDouble(), array[1].toDouble()};
}

Result<model::Ucs> readUcs(const QJsonObject& object, const QString& where) {
    const auto origin = readPoint(object, "origin", where);
    if (!origin) return std::unexpected{origin.error()};
    const auto angle = number(object, "angle", where);
    if (!angle) return std::unexpected{angle.error()};
    return model::Ucs{*origin, geo::Angle::fromRadians(*angle)};
}

QJsonObject ucsObject(const model::Ucs& ucs) {
    return {{"origin", QJsonArray{ucs.origin.x, ucs.origin.y}}, {"angle", ucs.angle.radians()}};
}

Result<model::NamedView> readView(const QJsonObject& object, const QString& where) {
    const auto center = readPoint(object, "center", where);
    if (!center) return std::unexpected{center.error()};
    const auto width = number(object, "width", where);
    if (!width) return std::unexpected{width.error()};
    const auto height = number(object, "height", where);
    if (!height) return std::unexpected{height.error()};
    if (*width <= 0.0 || *height <= 0.0) {
        return fail(said("%1: a view needs a width and a height").arg(where));
    }
    model::NamedView out{object.value(QLatin1String{"name"}).toString().toStdString(), {}, {*center, *width, *height, {}}};
    if (object.contains(QLatin1String{"level"})) {
        const auto level = number(object, "level", where);
        if (!level) return std::unexpected{level.error()};
        out.area.level = geo::Angle::fromRadians(*level);
    }
    out.space.value = static_cast<std::uint64_t>(object.value(QLatin1String{"space"}).toInteger());
    return out;
}

QJsonObject viewObject(const model::NamedView& view) {
    QJsonObject out{
        {"name", QString::fromStdString(view.name)},
        {"center", QJsonArray{view.area.center.x, view.area.center.y}},
        {"width", view.area.width},
        {"height", view.area.height},
    };
    if (view.area.level.radians() != 0.0) {
        out.insert("level", view.area.level.radians());
    }
    if (!view.space.isModel()) {
        out.insert("space", static_cast<qint64>(view.space.value));
    }
    return out;
}

Result<std::vector<model::ScreenPart>> readScreenParts(const QJsonArray& array, const QString& where) {
    std::vector<model::ScreenPart> out;
    for (const auto& value : array) {
        const auto object = value.toObject();
        const auto from = readPoint(object, "from", where);
        if (!from) return std::unexpected{from.error()};
        const auto to = readPoint(object, "to", where);
        if (!to) return std::unexpected{to.error()};
        const auto view = readView(object, where);
        if (!view) return std::unexpected{view.error()};
        out.push_back({{*from, *to}, view->area});
    }
    if (!model::areScreenParts(out)) {
        out.clear(); // no reason to refuse the drawing
    }
    return out;
}

QJsonArray screenPartsArray(const std::vector<model::ScreenPart>& parts) {
    QJsonArray out;
    for (const auto& [frame, area] : parts) {
        auto object = viewObject({{}, {}, area});
        object.remove(QLatin1String{"name"});
        object.insert("from", QJsonArray{frame.min.x, frame.min.y});
        object.insert("to", QJsonArray{frame.max.x, frame.max.y});
        out.append(object);
    }
    return out;
}

Result<std::uint8_t> channel(const QJsonObject& object, const char* key, const QString& where) {
    auto value = number(object, key, where);
    if (!value) {
        return std::unexpected{value.error()};
    }
    if (*value < 0.0 || *value > 255.0) {
        return fail(said("%1: color component \"%2\" is out of the range 0-255").arg(where, QLatin1String{key}));
    }
    return static_cast<std::uint8_t>(*value);
}

Result<model::ColorRgb> readColor(const QJsonObject& object, const QString& where) {
    auto value = field(object, "color", where);
    if (!value) {
        return std::unexpected{value.error()};
    }
    if (value->isString() && value->toString() == QStringLiteral("bylayer")) {
        return model::ColorRgb::fromByLayer();
    }
    if (value->isString() && value->toString() == QStringLiteral("byblock")) {
        return model::ColorRgb::fromByBlock();
    }
    if (!value->isObject()) {
        return fail(QStringLiteral("%1: invalid color").arg(where));
    }
    const QJsonObject rgb = value->toObject();
    const QString colorWhere = where + QStringLiteral(".color");
    auto r = channel(rgb, "r", colorWhere);
    auto g = channel(rgb, "g", colorWhere);
    auto b = channel(rgb, "b", colorWhere);
    if (!r) return std::unexpected{r.error()};
    if (!g) return std::unexpected{g.error()};
    if (!b) return std::unexpected{b.error()};
    return model::ColorRgb{*r, *g, *b, false};
}

struct LineStyle {
    model::LinetypeId linetype;
    model::Lineweight lineweight;
};

/// `fallback` fills in the fields that are missing.
Result<LineStyle> readLineStyle(
    const QJsonObject& object,
    const model::Document& document,
    LineStyle fallback,
    const QString& where
) {
    LineStyle style = fallback;
    if (const auto name = object.value(QLatin1String{"linetype"}); !name.isUndefined()) {
        const auto* linetype = document.findLinetypeByName(name.toString().toStdString());
        if (linetype == nullptr) {
            return fail(said("%1: unknown linetype \"%2\"").arg(where, name.toString()));
        }
        style.linetype = linetype->id;
    }
    if (const auto weight = object.value(QLatin1String{"lineweight"}); !weight.isUndefined()) {
        if (weight.toString() == QStringLiteral("default")) {
            style.lineweight = model::Lineweight::standard();
        } else if (weight.isDouble() && std::ranges::contains(model::kLineweights, weight.toInt(-1))) {
            style.lineweight = model::Lineweight{weight.toInt()};
        } else {
            return fail(said("%1: invalid lineweight").arg(where));
        }
    }
    return style;
}

/// A positive "linetype_scale", 1 when it is missing.
Result<double> readLinetypeScale(const QJsonObject& object, const QString& where) {
    const auto value = object.value(QLatin1String{"linetype_scale"});
    if (value.isUndefined()) {
        return 1.0;
    }
    if (!value.isDouble() || value.toDouble() <= 0.0) {
        return fail(said("%1: the linetype scale has to be positive").arg(where));
    }
    return value.toDouble();
}

/// The texts and strokes of a linetype.
Result<std::vector<geo::LineMark>> readLineMarks(const QJsonArray& list, const QString& where) {
    constexpr qsizetype kMost = 1000; // of marks, and of strokes and points in each
    constexpr qsizetype kLongestText = 200;
    const auto bad = [&] { return fail(said("%1: invalid symbol in a line").arg(where)); };
    if (list.size() > kMost) {
        return bad();
    }
    std::vector<geo::LineMark> marks;
    for (const auto& item : list) {
        const auto object = item.toObject();
        if (!object.value(QLatin1String{"at"}).isDouble()) {
            return bad();
        }
        geo::LineMark mark{.at = object.value(QLatin1String{"at"}).toDouble(), .offset = object.value(QLatin1String{"offset"}).toDouble()};
        const QString text = object.value(QLatin1String{"text"}).toString();
        mark.text = text.toStdString();
        mark.height = object.value(QLatin1String{"height"}).toDouble();
        mark.filled = object.value(QLatin1String{"filled"}).toBool();
        const auto strokes = object.value(QLatin1String{"strokes"}).toArray();
        if (text.isEmpty() ? strokes.isEmpty() || strokes.size() > kMost : text.size() > kLongestText || !(mark.height > 0.0)) {
            return bad();
        }
        for (const auto& stroke : strokes) {
            const auto points = stroke.toArray();
            if (points.size() < 2 || points.size() > kMost) {
                return bad();
            }
            auto& line = mark.strokes.emplace_back();
            for (const auto& p : points) {
                line.push_back({p[0].toDouble(), p[1].toDouble()});
            }
        }
        marks.push_back(std::move(mark));
    }
    return marks;
}

Result<void> readLinetypes(const QJsonObject& root, model::Document& document) {
    const auto list = root.value(QLatin1String{"linetypes"}).toArray();
    for (qsizetype i = 0; i < list.size(); ++i) {
        const QString where = QStringLiteral("linetypes[%1]").arg(i);
        const QJsonObject object = list[i].toObject();
        const QString name = object.value(QLatin1String{"name"}).toString();
        if (name.isEmpty()) {
            return fail(said("%1: a linetype needs a name").arg(where));
        }
        geo::LinePattern pattern;
        for (const auto& element : object.value(QLatin1String{"pattern"}).toArray()) {
            if (!element.isDouble()) {
                return fail(said("%1: invalid pattern").arg(where));
            }
            pattern.dashes.push_back(element.toDouble());
        }
        auto marks = readLineMarks(object.value(QLatin1String{"marks"}).toArray(), where);
        if (!marks) {
            return std::unexpected{marks.error()};
        }
        pattern.marks = std::move(*marks);
        pattern.fromEnds = object.value(QLatin1String{"from_ends"}).toBool();
        document.defineLinetype(
            name.toStdString(),
            object.value(QLatin1String{"description"}).toString().toStdString(),
            std::move(pattern)
        );
    }
    return {};
}

Result<model::Layer> readLayer(const QJsonObject& object, const model::Document& document, const QString& where) {
    auto style = readLineStyle(
        object, document, {model::LinetypeId::continuous(), model::Lineweight::standard()}, where
    );
    if (!style) return std::unexpected{style.error()};
    auto layerId = id(object, "id", where);
    auto name = field(object, "name", where);
    auto layerColor = readColor(object, where);
    auto visible = boolean(object, "visible", where);
    auto frozen = boolean(object, "frozen", where);
    auto locked = boolean(object, "locked", where);
    if (!layerId) return std::unexpected{layerId.error()};
    if (!name) return std::unexpected{name.error()};
    if (!name->isString() || name->toString().isEmpty()) {
        return fail(said("%1: a layer needs a name").arg(where));
    }
    if (!layerColor) return std::unexpected{layerColor.error()};
    if (!visible) return std::unexpected{visible.error()};
    if (!frozen) return std::unexpected{frozen.error()};
    if (!locked) return std::unexpected{locked.error()};

    model::Layer layer;
    layer.id = model::LayerId{*layerId};
    layer.name = name->toString().toStdString();
    layer.color = *layerColor;
    layer.color.byLayer = layer.color.byBlock = false;
    layer.visible = *visible;
    layer.frozen = *frozen;
    layer.locked = *locked;
    layer.linetype = style->linetype;
    layer.lineweight = style->lineweight;
    layer.printed = object.value(QLatin1String{"printed"}).toBool(true);
    return layer;
}

Result<geo::Polyline> readPolyline(const QJsonObject& object, const QString& where) {
    auto closed = boolean(object, "closed", where);
    auto vertices = field(object, "vertices", where);
    if (!closed) return std::unexpected{closed.error()};
    if (!vertices) return std::unexpected{vertices.error()};
    if (!vertices->isArray()) {
        return fail(said("%1: \"vertices\" is not a list").arg(where));
    }
    geo::Polyline polyline;
    polyline.closed = *closed;
    const QJsonArray array = vertices->toArray();
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QString vertexWhere = QStringLiteral("%1.vertices[%2]").arg(where).arg(i);
        const QJsonObject vertex = array[i].toObject();
        auto position = readPoint(vertex, "position", vertexWhere);
        auto bulge = number(vertex, "bulge", vertexWhere);
        if (!position) return std::unexpected{position.error()};
        if (!bulge) return std::unexpected{bulge.error()};
        const auto widths = vertex.value(QLatin1String{"widths"}).toArray();
        polyline.vertices.emplace_back(*position, *bulge, std::max(widths[0].toDouble(), 0.0), std::max(widths[1].toDouble(), 0.0));
    }
    if (polyline.vertices.size() < 2) {
        return fail(said("%1: a polyline needs at least 2 vertices").arg(where));
    }
    return polyline;
}

Result<std::vector<geo::Vec2>> readPoints(const QJsonObject& object, const char* key, const QString& where) {
    std::vector<geo::Vec2> out;
    for (const auto& value : object.value(QLatin1String{key}).toArray()) {
        const QJsonArray array = value.toArray();
        if (array.size() != 2 || !array[0].isDouble() || !array[1].isDouble()) {
            return fail(said("%1: list \"%2\" has an invalid point").arg(where, QLatin1String{key}));
        }
        out.emplace_back(array[0].toDouble(), array[1].toDouble());
    }
    return out;
}

Result<std::vector<double>> readNumbers(const QJsonObject& object, const char* key, const QString& where) {
    std::vector<double> out;
    for (const auto& value : object.value(QLatin1String{key}).toArray()) {
        if (!value.isDouble()) {
            return fail(said("%1: list \"%2\" has an invalid number").arg(where, QLatin1String{key}));
        }
        out.push_back(value.toDouble());
    }
    return out;
}

Result<geo::Spline> readSpline(const QJsonObject& object, const QString& where) {
    auto closed = boolean(object, "closed", where);
    auto degree = number(object, "degree", where);
    auto controls = readPoints(object, "controls", where);
    auto knots = readNumbers(object, "knots", where);
    auto weights = readNumbers(object, "weights", where);
    auto fitPoints = readPoints(object, "fit_points", where);
    if (!closed) return std::unexpected{closed.error()};
    if (!degree) return std::unexpected{degree.error()};
    if (!controls) return std::unexpected{controls.error()};
    if (!knots) return std::unexpected{knots.error()};
    if (!weights) return std::unexpected{weights.error()};
    if (!fitPoints) return std::unexpected{fitPoints.error()};
    geo::Spline spline;
    spline.closed = *closed;
    spline.degree = static_cast<int>(std::clamp(*degree, 0.0, 100.0)); // isValid() has the real limits
    spline.controls = std::move(*controls);
    spline.knots = std::move(*knots);
    spline.weights = std::move(*weights);
    spline.fitPoints = std::move(*fitPoints);
    if (!spline.isValid()) {
        return fail(QStringLiteral("%1: invalid spline").arg(where));
    }
    return spline;
}

Result<geo::Ellipse> readEllipse(const QJsonObject& object, const QString& where) {
    auto center = readPoint(object, "center", where);
    auto major = readPoint(object, "major_axis", where);
    auto ratio = number(object, "ratio", where);
    auto start = number(object, "start_param_rad", where);
    auto end = number(object, "end_param_rad", where);
    if (!center) return std::unexpected{center.error()};
    if (!major) return std::unexpected{major.error()};
    if (!ratio) return std::unexpected{ratio.error()};
    if (!start) return std::unexpected{start.error()};
    if (!end) return std::unexpected{end.error()};
    if (major->length() <= 0.0 || *ratio <= 0.0 || *ratio > 1.0) {
        return fail(said("%1: invalid axes of an ellipse").arg(where));
    }
    return geo::Ellipse{*center, *major, *ratio, geo::Angle::fromRadians(*start), geo::Angle::fromRadians(*end)};
}

/// Position of a name in one of the tables above.
template <std::size_t N>
Result<std::size_t> oneOf(
    const QJsonObject& object, const char* key, const std::array<const char*, N>& names, const QString& where
) {
    auto value = field(object, key, where);
    if (!value) return std::unexpected{value.error()};
    const QString name = value->toString();
    for (std::size_t i = 0; i < N; ++i) {
        if (name == QLatin1String{names[i]}) {
            return i;
        }
    }
    return fail(said("%1: unknown value \"%2\" of field \"%3\"").arg(where, name, QLatin1String{key}));
}

/// The style named under `key`. Files older than schema 7 name none: Standard.
Result<geo::TextStyle> readTextStyleName(
    const QJsonObject& object, const char* key, const model::Document& document, const QString& where
) {
    if (!object.contains(QLatin1String{key})) {
        return geo::TextStyle{};
    }
    const QString name = object.value(QLatin1String{key}).toString();
    const auto* style = document.findTextStyle(name.toStdString());
    if (style == nullptr) {
        return fail(said("%1: unknown text style \"%2\"").arg(where, name));
    }
    return *style;
}

Result<double> readWidthFactor(const QJsonObject& object, const QString& where) {
    auto factor = number(object, "width_factor", where);
    if (factor && *factor <= 0.0) {
        return fail(said("%1: the text width factor has to be positive").arg(where));
    }
    return factor;
}

Result<geo::Angle> readOblique(const QJsonObject& object, const QString& where) {
    auto radians = number(object, "oblique_rad", where);
    if (!radians) return std::unexpected{radians.error()};
    const auto angle = geo::Angle::fromRadians(*radians);
    if (std::abs(angle.degrees()) > geo::kMaxObliqueDegrees + geo::kDefaultEps) {
        return fail(said("%1: the oblique angle of the text is too large").arg(where));
    }
    return angle;
}

Result<geo::TextField> readField(const QJsonObject& object, const QString& where) {
    geo::TextField field;
    auto kind = oneOf(object, "kind", kFieldKinds, where);
    if (!kind) return std::unexpected{kind.error()};
    field.kind = static_cast<geo::TextFieldKind>(*kind);
    field.format = object.value(QLatin1String{"format"}).toString().toStdString();
    field.extension = object.value(QLatin1String{"extension"}).toBool(true);
    if (field.kind == geo::TextFieldKind::Object) {
        auto value = oneOf(object, "value", kObjectValues, where);
        if (!value) return std::unexpected{value.error()};
        field.value = static_cast<geo::TextObjectValue>(*value);
        field.object = static_cast<std::uint64_t>(std::max<qint64>(object.value(QLatin1String{"object"}).toInteger(), 0));
        field.factor = object.value(QLatin1String{"factor"}).toDouble(1.0);
        field.dataSet = object.value(QLatin1String{"data_set"}).toString().toStdString();
        field.dataField = object.value(QLatin1String{"data_field"}).toString().toStdString();
        if (object.contains(QLatin1String{"decimals"})) {
            field.decimals = object.value(QLatin1String{"decimals"}).toInt();
        }
    }
    return field;
}

/// Files older than schema 24 have no formats of parts.
Result<std::vector<geo::TextRun>> readRuns(const QJsonObject& object, const std::string& content, const QString& where) {
    std::vector<geo::TextRun> out;
    const auto letterAt = [&](double place) {
        if (place < 0.0 || place > static_cast<double>(content.size()) || place != std::floor(place)) {
            return false;
        }
        const auto i = static_cast<std::size_t>(place);
        return i == content.size() || (static_cast<unsigned char>(content[i]) & 0xc0u) != 0x80u;
    };
    for (const auto& value : object.value(QLatin1String{"runs"}).toArray()) {
        const auto source = value.toObject();
        auto from = number(source, "from", where);
        auto to = number(source, "to", where);
        if (!from) return std::unexpected{from.error()};
        if (!to) return std::unexpected{to.error()};
        if (!letterAt(*from) || !letterAt(*to)) {
            return fail(said("%1: a format outside the text").arg(where));
        }
        geo::TextRun run{static_cast<std::size_t>(*from), static_cast<std::size_t>(*to), {}};
        auto& format = run.format;
        for (const auto& [key, member] : kTextLines) {
            format.*member = source.value(QLatin1String{key}).toBool();
        }
        const int script = source.value(QLatin1String{"script"}).toInt();
        format.script = script == 2 ? geo::TextScript::Stack
            : script > 0           ? geo::TextScript::Super
            : script < 0           ? geo::TextScript::Sub
                                   : geo::TextScript::None;
        if (const auto font = source.value(QLatin1String{"font"}).toString(); !font.isEmpty()) {
            format.font = font.toStdString();
        }
        format.heightFactor = source.value(QLatin1String{"height_factor"}).toDouble(1.0);
        format.tracking = source.value(QLatin1String{"tracking"}).toDouble(1.0);
        if (format.heightFactor <= 0.0 || format.tracking <= 0.0) {
            return fail(said("%1: the height and spacing of letters have to be positive").arg(where));
        }
        if (source.contains(QLatin1String{"color"})) {
            auto rgb = readColor(source, where);
            if (!rgb) return std::unexpected{rgb.error()};
            format.color = geo::Rgb{rgb->r, rgb->g, rgb->b};
        }
        if (source.contains(QLatin1String{"width_factor"})) {
            auto factor = readWidthFactor(source, where);
            if (!factor) return std::unexpected{factor.error()};
            format.widthFactor = *factor;
        }
        if (source.contains(QLatin1String{"oblique_rad"})) {
            auto oblique = readOblique(source, where);
            if (!oblique) return std::unexpected{oblique.error()};
            format.oblique = *oblique;
        }
        if (source.contains(QLatin1String{"field"})) {
            auto field = readField(source.value(QLatin1String{"field"}).toObject(), where);
            if (!field) return std::unexpected{field.error()};
            format.field = std::move(*field);
        }
        out.push_back(std::move(run));
    }
    return out;
}

/// Files older than schema 25 have no formats of paragraphs.
Result<std::vector<geo::ParagraphFormat>> readParagraphs(const QJsonObject& object, const QString& where) {
    std::vector<geo::ParagraphFormat> out;
    for (const auto& value : object.value(QLatin1String{"paragraphs"}).toArray()) {
        const auto source = value.toObject();
        geo::ParagraphFormat format;
        if (source.contains(QLatin1String{"side"})) {
            auto side = oneOf(source, "side", kTextSides, where);
            if (!side) return std::unexpected{side.error()};
            format.side = static_cast<geo::TextSide>(*side);
        }
        if (source.contains(QLatin1String{"list"})) {
            auto list = oneOf(source, "list", kTextLists, where);
            if (!list) return std::unexpected{list.error()};
            format.list = static_cast<geo::TextList>(*list);
        }
        format.indent = source.value(QLatin1String{"indent"}).toDouble(0.0);
        if (format.indent < 0.0) {
            return fail(said("%1: negative indent of a list").arg(where));
        }
        out.push_back(format);
    }
    return out;
}

Result<geo::Text> readText(const QJsonObject& object, const model::Document& document, const QString& where) {
    auto position = readPoint(object, "position", where);
    auto height = number(object, "height", where);
    auto rotation = number(object, "rotation_rad", where);
    auto content = field(object, "content", where);
    auto alignH = oneOf(object, "align_h", kAlignH, where);
    auto alignV = oneOf(object, "align_v", kAlignV, where);
    if (!position) return std::unexpected{position.error()};
    if (!height) return std::unexpected{height.error()};
    if (!rotation) return std::unexpected{rotation.error()};
    if (!content) return std::unexpected{content.error()};
    if (!alignH) return std::unexpected{alignH.error()};
    if (!alignV) return std::unexpected{alignV.error()};
    if (*height <= 0.0) {
        return fail(said("%1: the text height has to be positive").arg(where));
    }
    if (!content->isString()) {
        return fail(said("%1: \"content\" is not a text").arg(where));
    }
    geo::Text text{
        *position, *height, geo::Angle::fromRadians(*rotation), content->toString().toStdString(),
        static_cast<geo::TextAlignH>(*alignH), static_cast<geo::TextAlignV>(*alignV)
    };
    auto style = readTextStyleName(object, "style", document, where);
    if (!style) return std::unexpected{style.error()};
    text.style = std::move(*style);
    if (object.contains(QLatin1String{"width_factor"})) {
        auto factor = readWidthFactor(object, where);
        if (!factor) return std::unexpected{factor.error()};
        text.widthFactor = *factor;
    }
    if (object.contains(QLatin1String{"oblique_rad"})) {
        auto oblique = readOblique(object, where);
        if (!oblique) return std::unexpected{oblique.error()};
        text.oblique = *oblique;
    }
    auto runs = readRuns(object, text.content, where);
    if (!runs) return std::unexpected{runs.error()};
    text.setRuns(std::move(*runs));
    auto paragraphs = readParagraphs(object, where);
    if (!paragraphs) return std::unexpected{paragraphs.error()};
    text.setParagraphs(std::move(*paragraphs));
    text.columnWidth = object.value(QLatin1String{"column_width"}).toDouble(0.0);
    text.spacingFactor = object.value(QLatin1String{"spacing"}).toDouble(1.0);
    if (text.columnWidth < 0.0 || text.spacingFactor <= 0.0) {
        return fail(said("%1: invalid frame width or line spacing").arg(where));
    }
    // Files older than schema 10 have no attributes.
    if (const auto attribute = object.value(QLatin1String{"attribute"}); !attribute.isUndefined()) {
        if (!attribute.isObject() || text.content.empty()) {
            return fail(said("%1: invalid block attribute").arg(where));
        }
        const auto fields = attribute.toObject();
        text.attribute = geo::AttributeDefinition{
            fields.value(QLatin1String{"prompt"}).toString().toStdString(),
            fields.value(QLatin1String{"default"}).toString().toStdString(),
            fields.value(QLatin1String{"hidden"}).toBool()
        };
    }
    return text;
}

Result<std::vector<geo::Polyline>> readLoops(const QJsonObject& object, const QString& where) {
    std::vector<geo::Polyline> out;
    const QJsonArray loops = object.value(QLatin1String{"loops"}).toArray();
    for (qsizetype i = 0; i < loops.size(); ++i) {
        auto loop = readPolyline(loops[i].toObject(), QStringLiteral("%1.loops[%2]").arg(where).arg(i));
        if (!loop) return std::unexpected{loop.error()};
        loop->closed = true;
        out.push_back(std::move(*loop));
    }
    if (out.empty()) {
        return fail(said("%1: the object has no outline").arg(where));
    }
    return out;
}

Result<geo::Hatch> readHatch(const QJsonObject& object, const QString& where) {
    auto scale = number(object, "scale", where);
    auto rotation = number(object, "rotation_rad", where);
    auto origin = readPoint(object, "origin", where);
    if (!scale) return std::unexpected{scale.error()};
    if (!rotation) return std::unexpected{rotation.error()};
    if (!origin) return std::unexpected{origin.error()};
    if (*scale <= 0.0) {
        return fail(said("%1: the hatch scale has to be positive").arg(where));
    }
    geo::Hatch hatch;
    hatch.scale = *scale;
    hatch.rotation = geo::Angle::fromRadians(*rotation);
    hatch.origin = *origin;
    hatch.pattern.name = object.value(QLatin1String{"pattern"}).toString().toStdString();
    if (const auto* known = geo::findHatchPattern(hatch.pattern.name)) {
        hatch.pattern.description = known->description;
    }

    auto loops = readLoops(object, where);
    if (!loops) return std::unexpected{loops.error()};
    hatch.loops = std::move(*loops);

    const QJsonArray lines = object.value(QLatin1String{"pattern_lines"}).toArray();
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString lineWhere = QStringLiteral("%1.pattern_lines[%2]").arg(where).arg(i);
        const QJsonObject source = lines[i].toObject();
        auto angle = number(source, "angle_rad", lineWhere);
        auto base = readPoint(source, "base", lineWhere);
        auto offset = readPoint(source, "offset", lineWhere);
        if (!angle) return std::unexpected{angle.error()};
        if (!base) return std::unexpected{base.error()};
        if (!offset) return std::unexpected{offset.error()};
        geo::HatchLine line{geo::Angle::fromRadians(*angle), *base, *offset, {}};
        for (const auto& dash : source.value(QLatin1String{"dashes"}).toArray()) {
            if (!dash.isDouble()) {
                return fail(said("%1: \"dashes\" contains something other than numbers").arg(lineWhere));
            }
            line.dashes.push_back(dash.toDouble());
        }
        hatch.pattern.lines.push_back(std::move(line));
    }
    if (object.contains(QLatin1String{"gradient"})) {
        const QJsonObject source = object.value(QLatin1String{"gradient"}).toObject();
        const QString gradientWhere = where + QStringLiteral(".gradient");
        auto shape = oneOf(source, "shape", kGradientShapes, gradientWhere);
        auto first = readColor(source.value(QLatin1String{"first"}).toObject(), gradientWhere + QStringLiteral(".first"));
        auto second = readColor(source.value(QLatin1String{"second"}).toObject(), gradientWhere + QStringLiteral(".second"));
        if (!shape) return std::unexpected{shape.error()};
        if (!first) return std::unexpected{first.error()};
        if (!second) return std::unexpected{second.error()};
        hatch.gradient = geo::HatchGradient{
            static_cast<geo::GradientShape>(*shape), {first->r, first->g, first->b}, {second->r, second->g, second->b},
            source.value(QLatin1String{"centered"}).toBool(true)
        };
        hatch.pattern = {};
    }
    hatch.cover = object.value(QLatin1String{"cover"}).toBool(false);
    return hatch;
}

Result<geo::Dimension> readDimension(const QJsonObject& object, const model::Document& document, const QString& where) {
    auto kind = oneOf(object, "kind", kDimensionKinds, where);
    auto first = readPoint(object, "first", where);
    auto second = readPoint(object, "second", where);
    auto linePoint = readPoint(object, "line_point", where);
    if (!kind) return std::unexpected{kind.error()};
    if (!first) return std::unexpected{first.error()};
    if (!second) return std::unexpected{second.error()};
    if (!linePoint) return std::unexpected{linePoint.error()};

    geo::Dimension d;
    d.kind = static_cast<geo::DimensionKind>(*kind);
    d.first = *first;
    d.second = *second;
    d.linePoint = *linePoint;
    if (d.kind == geo::DimensionKind::Linear || d.kind == geo::DimensionKind::Ordinate) {
        auto rotation = number(object, "rotation_rad", where);
        if (!rotation) return std::unexpected{rotation.error()};
        d.rotation = geo::Angle::fromRadians(*rotation);
    }
    if (hasVertex(d.kind)) {
        auto vertex = readPoint(object, "vertex", where);
        if (!vertex) return std::unexpected{vertex.error()};
        d.vertex = *vertex;
    }
    if (d.kind == geo::DimensionKind::JoggedRadius) {
        auto jog = number(object, "jog", where);
        if (!jog) return std::unexpected{jog.error()};
        d.jog = std::clamp(*jog, 0.0, 1.0);
    }
    d.text = object.value(QLatin1String{"text"}).toString().toStdString();
    if (object.contains(QLatin1String{"text_shift"})) {
        auto shift = number(object, "text_shift", where);
        if (!shift) return std::unexpected{shift.error()};
        d.textShift = *shift;
    }
    if (object.contains(QLatin1String{"view_factor"})) {
        auto factor = number(object, "view_factor", where);
        if (!factor) return std::unexpected{factor.error()};
        if (*factor <= 0.0) {
            return fail(said("%1: the dimension factor has to be positive").arg(where));
        }
        d.viewFactor = *factor;
    }
    if (object.contains(QLatin1String{"text_angle_rad"})) {
        auto angle = number(object, "text_angle_rad", where);
        if (!angle) return std::unexpected{angle.error()};
        d.textAngle = geo::Angle::fromRadians(*angle);
    }
    if (object.contains(QLatin1String{"slant_rad"})) {
        auto slant = number(object, "slant_rad", where);
        if (!slant) return std::unexpected{slant.error()};
        const auto axis = d.kind == geo::DimensionKind::Aligned ? (d.second - d.first).angle() : d.rotation;
        d.slantTo(axis + geo::Angle::fromRadians(*slant));
    }
    for (const auto& gap : object.value(QLatin1String{"breaks"}).toArray()) {
        auto from = readPoint(gap.toObject(), "from", where);
        auto to = readPoint(gap.toObject(), "to", where);
        if (!from) return std::unexpected{from.error()};
        if (!to) return std::unexpected{to.error()};
        d.breaks.emplace_back(*from, *to);
    }
    if (object.contains(QLatin1String{"level_rad"})) {
        auto level = number(object, "level_rad", where);
        if (!level) return std::unexpected{level.error()};
        d.level = geo::Angle::fromRadians(*level);
    }
    const QString styleName = object.value(QLatin1String{"style"}).toString();
    const auto* style = document.findDimensionStyle(styleName.toStdString());
    if (style == nullptr) {
        return fail(said("%1: unknown dimension style \"%2\"").arg(where, styleName));
    }
    d.style = *style;
    return d;
}

Result<geo::TableStyle> readTableStyle(const QJsonObject& object, const model::Document& document, const QString& where) {
    geo::TableStyle style;
    style.name = object.value(QLatin1String{"name"}).toString().toStdString();
    if (style.name.empty()) {
        return fail(said("%1: a table style needs a name").arg(where));
    }
    for (const auto& [key, target] : {
             std::pair{"title_height", &style.titleHeight}, std::pair{"header_height", &style.headerHeight},
             std::pair{"data_height", &style.dataHeight}, std::pair{"margin", &style.margin},
         }) {
        auto value = number(object, key, where);
        if (!value) return std::unexpected{value.error()};
        if (*value < 0.0 || (target != &style.margin && *value <= 0.0)) {
            return fail(said("%1: value of field \"%2\" is not allowed").arg(where, QLatin1String{key}));
        }
        *target = *value;
    }
    auto textStyle = readTextStyleName(object, "text_style", document, where);
    auto align = oneOf(object, "align_h", kAlignH, where);
    auto borders = oneOf(object, "borders", kTableBorders, where);
    auto decimals = number(object, "decimals", where);
    if (!textStyle) return std::unexpected{textStyle.error()};
    if (!align) return std::unexpected{align.error()};
    if (!borders) return std::unexpected{borders.error()};
    if (!decimals) return std::unexpected{decimals.error()};
    style.textStyle = std::move(*textStyle);
    style.align = static_cast<geo::TextAlignH>(*align);
    style.borders = static_cast<geo::TableBorders>(*borders);
    style.decimals = static_cast<int>(std::clamp(*decimals, 0.0, 8.0));
    style.decimalSeparator = object.value(QLatin1String{"decimal_separator"}).toString() == QStringLiteral(".") ? '.' : ',';
    return style;
}

/// Files older than schema 13 have no table styles: the document keeps Standard.
Result<void> readTableStyles(const QJsonObject& root, model::Document& document) {
    const auto list = root.value(QLatin1String{"table_styles"}).toArray();
    if (list.isEmpty()) {
        return {};
    }
    model::TableStyles table;
    table.styles.clear();
    const auto active = root.value(QLatin1String{"active_table_style"}).toString().toStdString();
    for (qsizetype i = 0; i < list.size(); ++i) {
        auto style = readTableStyle(list[i].toObject(), document, QStringLiteral("table_styles[%1]").arg(i));
        if (!style) return std::unexpected{style.error()};
        if (style->name == active) {
            table.current = table.styles.size();
        }
        table.styles.push_back(std::move(*style));
    }
    document.setTableStyles(std::move(table));
    return {};
}

/// The style and what goes with it. Until schema 12 a table had a text style
/// and one height for all its texts.
Result<void> readTableLook(const QJsonObject& object, const model::Document& document, const QString& where, geo::Table& table) {
    if (object.contains(QLatin1String{"text_height"})) {
        auto height = number(object, "text_height", where);
        auto align = oneOf(object, "align_h", kAlignH, where);
        auto style = readTextStyleName(object, "style", document, where);
        if (!height) return std::unexpected{height.error()};
        if (!align) return std::unexpected{align.error()};
        if (!style) return std::unexpected{style.error()};
        table.style.name = "Tabela " + style->name;
        table.style.textStyle = std::move(*style);
        table.style.titleHeight = table.style.dataHeight;
        table.scale = *height / table.style.dataHeight;
        table.align = static_cast<geo::TextAlignH>(*align);
        return {};
    }
    auto scale = number(object, "scale", where);
    if (!scale) return std::unexpected{scale.error()};
    table.scale = *scale;
    if (object.contains(QLatin1String{"align_h"})) {
        auto align = oneOf(object, "align_h", kAlignH, where);
        if (!align) return std::unexpected{align.error()};
        table.align = static_cast<geo::TextAlignH>(*align);
    }
    const QString name = object.value(QLatin1String{"style"}).toString();
    const auto* style = document.findTableStyle(name.toStdString());
    if (style == nullptr) {
        return fail(said("%1: unknown table style \"%2\"").arg(where, name));
    }
    table.style = *style;
    table.header = object.value(QLatin1String{"header"}).toBool();
    for (const auto& item : object.value(QLatin1String{"merged"}).toArray()) {
        const auto numbers = item.toArray();
        const auto at = [&](qsizetype i) { return static_cast<std::size_t>(std::max(numbers.at(i).toInt(), 0)); };
        table.merged.push_back({at(0), at(1), at(2), at(3)});
    }
    return {};
}

Result<geo::Table> readTable(const QJsonObject& object, const model::Document& document, const QString& where) {
    auto position = readPoint(object, "position", where);
    auto rotation = number(object, "rotation_rad", where);
    if (!position) return std::unexpected{position.error()};
    if (!rotation) return std::unexpected{rotation.error()};
    geo::Table table;
    table.position = *position;
    table.rotation = geo::Angle::fromRadians(*rotation);
    table.title = object.value(QLatin1String{"title"}).toBool();
    for (const auto& size : object.value(QLatin1String{"columns"}).toArray()) {
        table.columns.push_back(size.toDouble());
    }
    for (const auto& size : object.value(QLatin1String{"rows"}).toArray()) {
        table.rows.push_back(size.toDouble());
    }
    for (const auto& cell : object.value(QLatin1String{"cells"}).toArray()) {
        table.cells.push_back(cell.toString().toStdString());
    }
    if (auto look = readTableLook(object, document, where, table); !look) {
        return std::unexpected{look.error()};
    }
    if (!table.isValid()) {
        return fail(said("%1: invalid sizes or cells of a table").arg(where));
    }
    for (const auto& value : object.value(QLatin1String{"fields"}).toArray()) {
        const auto source = value.toObject();
        auto field = readField(source, where);
        if (!field) return std::unexpected{field.error()};
        const int row = source.value(QLatin1String{"row"}).toInt(-1);
        const int column = source.value(QLatin1String{"column"}).toInt(-1);
        if (row < 0 || column < 0 || row >= std::ssize(table.rows) || column >= std::ssize(table.columns)) {
            return fail(said("%1: invalid sizes or cells of a table").arg(where));
        }
        table.setField(static_cast<std::size_t>(row), static_cast<std::size_t>(column), std::move(*field));
    }
    return table;
}

Result<geo::Leader> readLeader(const QJsonObject& object, const model::Document& document, const QString& where) {
    auto rotation = number(object, "rotation_rad", where);
    if (!rotation) return std::unexpected{rotation.error()};
    geo::Leader leader;
    for (const auto& item : object.value(QLatin1String{"points"}).toArray()) {
        auto point = readPoint(QJsonObject{{"point", item}}, "point", where);
        if (!point) return std::unexpected{point.error()};
        leader.points.push_back(*point);
    }
    if (leader.points.size() < 2) {
        return fail(said("%1: a leader needs at least two points").arg(where));
    }
    for (const auto& item : object.value(QLatin1String{"branches"}).toArray()) {
        auto branch = readPoints(QJsonObject{{"branches", item}}, "branches", where);
        if (!branch) return std::unexpected{branch.error()};
        if (branch->empty()) {
            return fail(said("%1: a leader needs at least two points").arg(where));
        }
        leader.branches.push_back(std::move(*branch));
    }
    leader.text = object.value(QLatin1String{"text"}).toString().toStdString();
    leader.rotation = geo::Angle::fromRadians(*rotation);
    const QString styleName = object.value(QLatin1String{"style"}).toString();
    if (const auto* style = document.findLeaderStyle(styleName.toStdString())) {
        leader.style = *style;
    } else if (const auto* older = document.findDimensionStyle(styleName.toStdString())) { // before schema 54
        leader.style = geo::leaderStyleOf(*older);
    } else {
        return fail(said("%1: unknown leader style \"%2\"").arg(where, styleName));
    }
    return leader;
}

Result<model::Multiline> readMultiline(const QJsonObject& object, const model::Document& document, const QString& where) {
    model::Multiline line;
    auto points = readPoints(object, "points", where);
    if (!points) return std::unexpected{points.error()};
    line.points = std::move(*points);
    auto scale = number(object, "scale", where);
    if (!scale) return std::unexpected{scale.error()};
    line.scale = *scale;
    if (line.points.size() < 2 || line.scale == 0.0) {
        return fail(said("%1: a multiline needs at least two points and a scale").arg(where));
    }
    const QString styleName = object.value(QLatin1String{"style"}).toString();
    const auto* style = document.findMultilineStyle(styleName.toStdString());
    if (style == nullptr) {
        return fail(said("%1: unknown multiline style \"%2\"").arg(where, styleName));
    }
    line.style = *style;
    const auto align = std::ranges::find(kMultilineAlign, object.value(QLatin1String{"align"}).toString().toStdString());
    if (align != kMultilineAlign.end()) {
        line.align = static_cast<model::MultilineAlign>(align - kMultilineAlign.begin());
    }
    line.closed = object.value(QLatin1String{"closed"}).toBool();
    line.startCap = object.value(QLatin1String{"start_cap"}).toBool(true);
    line.endCap = object.value(QLatin1String{"end_cap"}).toBool(true);
    for (const auto& value : object.value(QLatin1String{"cuts"}).toArray()) {
        const auto cut = value.toObject();
        auto from = number(cut, "from", where);
        if (!from) return std::unexpected{from.error()};
        const int segment = cut.value(QLatin1String{"segment"}).toInt(-1);
        const int element = cut.value(QLatin1String{"line"}).toInt(-1);
        if (segment < 0 || element < 0) {
            return fail(said("%1: invalid gap of a multiline").arg(where));
        }
        const auto to = cut.value(QLatin1String{"to"});
        line.cuts.push_back({
            static_cast<std::size_t>(segment), static_cast<std::size_t>(element), *from,
            to.isDouble() ? std::optional{to.toDouble()} : std::nullopt
        });
    }
    return line;
}

Result<geo::DimensionStyle> readDimensionStyle(
    const QJsonObject& object, const model::Document& document, const QString& where
) {
    geo::DimensionStyle style;
    style.name = object.value(QLatin1String{"name"}).toString().toStdString();
    if (style.name.empty()) {
        return fail(said("%1: a dimension style needs a name").arg(where));
    }
    struct Size {
        const char* key;
        double& target;
        bool positive;
    };
    for (const auto& size : {
             Size{"text_height", style.textHeight, true},
             Size{"arrow_size", style.arrowSize, false},
             Size{"extension_offset", style.extensionOffset, false},
             Size{"extension_beyond", style.extensionBeyond, false},
             Size{"text_gap", style.textGap, false},
             Size{"baseline_spacing", style.baselineSpacing, false},
             Size{"scale", style.scale, true},
             Size{"length_factor", style.lengthFactor, true},
         }) {
        auto value = number(object, size.key, where);
        if (!value) return std::unexpected{value.error()};
        if (*value < 0.0 || (size.positive && *value <= 0.0)) {
            return fail(said("%1: value of field \"%2\" is not allowed").arg(where, QLatin1String{size.key}));
        }
        size.target = *value;
    }
    auto decimals = number(object, "decimals", where);
    auto angleDecimals = number(object, "angle_decimals", where);
    auto trimZeros = boolean(object, "trim_zeros", where);
    auto arrow = oneOf(object, "arrow", kDimensionArrows, where);
    const QString separator = object.value(QLatin1String{"decimal_separator"}).toString();
    if (!decimals) return std::unexpected{decimals.error()};
    if (!angleDecimals) return std::unexpected{angleDecimals.error()};
    if (!trimZeros) return std::unexpected{trimZeros.error()};
    if (!arrow) return std::unexpected{arrow.error()};
    if (separator != QStringLiteral(",") && separator != QStringLiteral(".")) {
        return fail(said("%1: the decimal separator has to be a comma or a period").arg(where));
    }
    style.decimals = static_cast<int>(std::clamp(*decimals, 0.0, 8.0));
    style.angleDecimals = static_cast<int>(std::clamp(*angleDecimals, 0.0, 8.0));
    style.trimZeros = *trimZeros;
    style.arrow = static_cast<geo::DimensionArrow>(*arrow);
    style.decimalSeparator = separator.front().toLatin1();
    auto textStyle = readTextStyleName(object, "text_style", document, where);
    if (!textStyle) return std::unexpected{textStyle.error()};
    style.textStyle = std::move(*textStyle);
    style.annotative = object.value(QLatin1String{"annotative"}).toBool();
    return style;
}

/// Files older than schema 7 have no text styles: the document keeps Standard.
Result<void> readTextStyles(const QJsonObject& root, model::Document& document) {
    const auto list = root.value(QLatin1String{"text_styles"}).toArray();
    if (list.isEmpty()) {
        return {};
    }
    model::TextStyles table;
    table.styles.clear();
    const auto active = root.value(QLatin1String{"active_text_style"}).toString().toStdString();
    for (qsizetype i = 0; i < list.size(); ++i) {
        const auto object = list[i].toObject();
        const auto where = QStringLiteral("text_styles[%1]").arg(i);
        geo::TextStyle style;
        style.name = object.value(QLatin1String{"name"}).toString().toStdString();
        style.font = object.value(QLatin1String{"font"}).toString().toStdString();
        if (style.name.empty() || style.font.empty()) {
            return fail(said("%1: a text style needs a name and a font").arg(where));
        }
        auto height = number(object, "fixed_height", where);
        auto factor = readWidthFactor(object, where);
        auto oblique = readOblique(object, where);
        if (!height) return std::unexpected{height.error()};
        if (!factor) return std::unexpected{factor.error()};
        if (!oblique) return std::unexpected{oblique.error()};
        if (*height < 0.0) {
            return fail(said("%1: the text height cannot be negative").arg(where));
        }
        style.fixedHeight = *height;
        style.widthFactor = *factor;
        style.oblique = *oblique;
        style.annotative = object.value(QLatin1String{"annotative"}).toBool();
        if (style.name == active) {
            table.current = table.styles.size();
        }
        table.styles.push_back(std::move(style));
    }
    document.setTextStyles(std::move(table));
    return {};
}

/// Files older than schema 4 have no styles: the document keeps ISO-25.
Result<void> readDimensionStyles(const QJsonObject& root, model::Document& document) {
    const auto list = root.value(QLatin1String{"dimension_styles"}).toArray();
    if (list.isEmpty()) {
        return {};
    }
    model::DimensionStyles table;
    table.styles.clear();
    const auto active = root.value(QLatin1String{"active_dimension_style"}).toString().toStdString();
    for (qsizetype i = 0; i < list.size(); ++i) {
        auto style = readDimensionStyle(list[i].toObject(), document, QStringLiteral("dimension_styles[%1]").arg(i));
        if (!style) return std::unexpected{style.error()};
        if (style->name == active) {
            table.current = table.styles.size();
        }
        table.styles.push_back(std::move(*style));
    }
    document.setDimensionStyles(std::move(table));
    return {};
}

/// Files older than schema 54 have none; see geo::firstLeaderStyle().
Result<void> readLeaderStyles(const QJsonObject& root, model::Document& document) {
    const auto list = root.value(QLatin1String{"leader_styles"}).toArray();
    model::LeaderStyles table;
    if (list.isEmpty()) {
        table.styles = {geo::firstLeaderStyle(document.currentDimensionStyle())};
        document.setLeaderStyles(std::move(table));
        return {};
    }
    table.styles.clear();
    const auto active = root.value(QLatin1String{"active_leader_style"}).toString().toStdString();
    for (qsizetype i = 0; i < list.size(); ++i) {
        const auto object = list[i].toObject();
        const auto where = QStringLiteral("leader_styles[%1]").arg(i);
        geo::LeaderStyle style;
        style.name = object.value(QLatin1String{"name"}).toString().toStdString();
        if (style.name.empty()) {
            return fail(said("%1: a leader style needs a name").arg(where));
        }
        struct Size {
            const char* key;
            double& target;
            bool positive;
        };
        for (const auto& size : {
                 Size{"arrow_size", style.arrowSize, false},
                 Size{"text_height", style.textHeight, true},
                 Size{"text_gap", style.textGap, false},
                 Size{"scale", style.scale, true},
             }) {
            auto value = number(object, size.key, where);
            if (!value) return std::unexpected{value.error()};
            if (*value < 0.0 || (size.positive && *value <= 0.0)) {
                return fail(said("%1: value of field \"%2\" is not allowed").arg(where, QLatin1String{size.key}));
            }
            size.target = *value;
        }
        auto textStyle = readTextStyleName(object, "text_style", document, where);
        if (!textStyle) return std::unexpected{textStyle.error()};
        style.textStyle = std::move(*textStyle);
        style.annotative = object.value(QLatin1String{"annotative"}).toBool();
        if (style.name == active) {
            table.current = table.styles.size();
        }
        table.styles.push_back(std::move(style));
    }
    document.setLeaderStyles(std::move(table));
    return {};
}

model::MultilineCap readCap(const QJsonObject& object) {
    model::MultilineCap cap;
    cap.line = object.value(QLatin1String{"line"}).toBool();
    cap.outerArc = object.value(QLatin1String{"outer_arc"}).toBool();
    cap.innerArcs = object.value(QLatin1String{"inner_arcs"}).toBool();
    cap.angle = std::clamp(object.value(QLatin1String{"angle"}).toDouble(cap.angle), cap.kLeastAngle, cap.kMostAngle);
    return cap;
}

/// Files older than schema 59 have none.
Result<void> readMultilineStyles(const QJsonObject& root, model::Document& document) {
    const auto list = root.value(QLatin1String{"multiline_styles"}).toArray();
    const auto active = root.value(QLatin1String{"active_multiline_style"}).toString().toStdString();
    model::MultilineStyles table{{}, 0};
    for (qsizetype i = 0; i < list.size(); ++i) {
        const auto object = list[i].toObject();
        const auto where = QStringLiteral("multiline_styles[%1]").arg(i);
        model::MultilineStyle style;
        style.name = object.value(QLatin1String{"name"}).toString().toStdString();
        style.description = object.value(QLatin1String{"description"}).toString().toStdString();
        style.elements.clear();
        for (const auto& value : object.value(QLatin1String{"elements"}).toArray()) {
            const auto one = value.toObject();
            auto offset = number(one, "offset", where);
            if (!offset) return std::unexpected{offset.error()};
            auto color = readColor(one, where);
            if (!color) return std::unexpected{color.error()};
            auto look = readLineStyle(one, document, {model::LinetypeId::byLayer(), model::Lineweight::byLayer()}, where);
            if (!look) return std::unexpected{look.error()};
            style.elements.push_back({*offset, *color, look->linetype});
        }
        if (style.name.empty() || style.elements.empty() || style.elements.size() > model::MultilineStyle::kMostElements) {
            return fail(said("%1: a multiline style needs a name and 1 to 16 lines").arg(where));
        }
        style.start = readCap(object.value(QLatin1String{"start"}).toObject());
        style.end = readCap(object.value(QLatin1String{"end"}).toObject());
        style.joints = object.value(QLatin1String{"joints"}).toBool();
        if (const auto fill = object.value(QLatin1String{"fill"}); !fill.isUndefined()) {
            auto color = readColor(QJsonObject{{QStringLiteral("color"), fill}}, where);
            if (!color) return std::unexpected{color.error()};
            style.fill = *color;
        }
        if (style.name == active) {
            table.current = table.styles.size();
        }
        table.styles.push_back(std::move(style));
    }
    if (!table.styles.empty()) {
        document.setMultilineStyles(std::move(table));
    }
    return {};
}

/// Files older than schema 58 have none.
void readImageSettings(const QJsonObject& root, model::Document& document) {
    const auto object = root.value(QLatin1String{"images"}).toObject();
    model::ImageSettings settings;
    const auto mode = [&](const char* key, model::FrameMode usual) {
        const int value = object.value(QLatin1String{key}).toInt(-1);
        return value >= 0 && value <= 2 ? static_cast<model::FrameMode>(value) : usual;
    };
    settings.imageFrames = mode("frames", settings.imageFrames);
    settings.clipFrames = mode("clip_frames", settings.clipFrames);
    settings.draft = object.value(QLatin1String{"draft"}).toBool();
    document.setImageSettings(settings);
}

/// Files older than schema 54 have neither of them.
Result<void> readPointsAndScales(const QJsonObject& root, model::Document& document) {
    if (const auto value = root.value(QLatin1String{"points"}); !value.isUndefined()) {
        auto size = number(value.toObject(), "size", QStringLiteral("points"));
        if (!size) return std::unexpected{size.error()};
        const model::PointStyle style{value.toObject().value(QLatin1String{"mode"}).toInt(-1), *size};
        if (!style.isValid()) {
            return fail(said("%1: value of field \"%2\" is not allowed").arg(QStringLiteral("points"), QStringLiteral("mode")));
        }
        document.setPointStyle(style);
    }
    std::vector<double> scales;
    for (const auto& scale : root.value(QLatin1String{"scales"}).toArray()) {
        scales.push_back(scale.toDouble());
    }
    document.setScales(std::move(scales));
    return {};
}

/// Files older than schema 31 have no clips.
Result<model::InsertClip> readClip(const QJsonObject& object, const QString& where) {
    model::InsertClip clip;
    if (object.contains(QStringLiteral("clip"))) {
        auto outline = readPoints(object, "clip", where);
        if (!outline) return std::unexpected{outline.error()};
        clip.outline = std::move(*outline);
        if (!geo::isSimpleOutline(clip.outline)) {
            return fail(said("%1: invalid clip boundary").arg(where));
        }
        clip.on = object.value(QStringLiteral("clip_on")).toBool(true);
    }
    return clip;
}

/// The place of the text in `names`; 0 when it is missing or unknown.
std::size_t placeOf(const QJsonValue& value, std::span<const char* const> names) {
    const auto it = std::ranges::find_if(names, [text = value.toString()](const char* name) { return text == QLatin1String{name}; });
    return it != names.end() ? static_cast<std::size_t>(it - names.begin()) : 0;
}

/// makeBlock() drops what does not suit the objects.
std::vector<model::ConstraintPlace> readPlaces(const QJsonObject& object) {
    std::vector<model::ConstraintPlace> out;
    for (const auto& item : object.value(QLatin1String{"places"}).toArray()) {
        const auto its = item.toObject();
        out.push_back({
            model::EntityId{static_cast<std::uint64_t>(std::max<qint64>(its.value(QLatin1String{"object"}).toInteger(), 0))},
            static_cast<std::uint32_t>(std::clamp<qint64>(its.value(QLatin1String{"side"}).toInteger(), 0, 1'000'000)),
            static_cast<model::ConstraintSpot>(placeOf(its.value(QLatin1String{"spot"}), kSpotNames))
        });
    }
    return out;
}

std::vector<model::BlockConstraint> readConstraints(const QJsonObject& object) {
    std::vector<model::BlockConstraint> out;
    for (const auto& item : object.value(QLatin1String{"constraints"}).toArray()) {
        const auto its = item.toObject();
        out.push_back({static_cast<model::ConstraintKind>(placeOf(its.value(QLatin1String{"kind"}), kConstraintNames)), readPlaces(its)});
    }
    return out;
}

/// Files older than schema 36 have no dynamic blocks.
Result<model::BlockBehavior> readBehavior(const QJsonObject& block, const QString& where) {
    model::BlockBehavior out;
    const auto offIn = [](const QJsonObject& object) {
        return static_cast<std::uint32_t>(object.value(QLatin1String{"off_in"}).toInteger());
    };
    for (const auto& item : block.value(QLatin1String{"lengths"}).toArray()) {
        const auto object = item.toObject();
        auto start = readPoint(object, "start", where);
        auto end = readPoint(object, "end", where);
        if (!start) return std::unexpected{start.error()};
        if (!end) return std::unexpected{end.error()};
        const auto value = [&](const char* key) { return object.value(QLatin1String{key}).toDouble(); };
        model::BlockParameter p{object.value(QLatin1String{"name"}).toString().toStdString(), *start, *end};
        p.kind = static_cast<model::BlockParameterKind>(placeOf(object.value(QLatin1String{"kind"}), kParameterNames));
        p.least = value("least");
        p.most = value("most");
        p.step = value("step");
        p.bothWays = object.value(QLatin1String{"both_ways"}).toBool();
        p.joined = object.value(QLatin1String{"joined"}).toBool();
        p.offIn = offIn(object);
        if (const auto measure = object.value(QLatin1String{"measure"}); !measure.isUndefined()) {
            p.measure = model::BlockMeasure{static_cast<model::MeasureKind>(placeOf(measure, kMeasureNames)), readPlaces(object)};
            const bool isAngle = p.measure->kind == model::MeasureKind::Angle;
            p.kind = isAngle ? model::BlockParameterKind::Turn : model::BlockParameterKind::Length;
            p.joined = p.bothWays = false;
            p.formula = object.value(QLatin1String{"formula"}).toString().toStdString();
        }
        for (const auto& size : object.value(QLatin1String{"sizes"}).toArray()) {
            p.sizes.push_back(size.toDouble());
        }
        for (const auto& action : object.value(QLatin1String{"stretches"}).toArray()) {
            const auto own = action.toObject();
            auto frame = model::BlockAction::everything();
            if (own.contains(QLatin1String{"min"})) {
                auto low = readPoint(own, "min", where);
                auto high = readPoint(own, "max", where);
                if (!low) return std::unexpected{low.error()};
                if (!high) return std::unexpected{high.error()};
                frame = geo::BoundingBox::fromTwoPoints(*low, *high);
            }
            p.actions.push_back({
                frame, own.value(QLatin1String{"factor"}).toDouble(1.0), own.value(QLatin1String{"at_start"}).toBool(),
                static_cast<model::BlockActionKind>(placeOf(own.value(QLatin1String{"kind"}), kActionNames)),
                own.value(QLatin1String{"spacing"}).toDouble(), offIn(own)
            });
            p.actions.back().angle = own.value(QLatin1String{"angle"}).toDouble();
            for (const auto& item : own.value(QLatin1String{"spared"}).toArray()) {
                auto low = readPoint(item.toObject(), "min", where);
                auto high = readPoint(item.toObject(), "max", where);
                if (!low) return std::unexpected{low.error()};
                if (!high) return std::unexpected{high.error()};
                p.actions.back().spared.push_back(geo::BoundingBox::fromTwoPoints(*low, *high));
            }
            if (own.contains(QLatin1String{"base"})) {
                auto base = readPoint(own, "base", where);
                if (!base) return std::unexpected{base.error()};
                p.actions.back().base = *base;
            }
        }
        // The ends of a measured one follow its objects, which can meet.
        const bool needsBoth = p.kind != model::BlockParameterKind::Place && !p.measure;
        if (p.name.empty() || (needsBoth && p.drawn() <= geo::kDefaultEps) || out.has(p.name)) {
            return fail(said("%1: invalid parameter of a block").arg(where));
        }
        out.parameters.push_back(std::move(p));
    }
    for (const auto& item : block.value(QLatin1String{"variables"}).toArray()) {
        model::BlockVariable v{item[QLatin1String{"name"}].toString().toStdString(), item[QLatin1String{"formula"}].toString().toStdString()};
        if (v.name.empty() || out.has(v.name)) {
            return fail(said("%1: invalid parameter of a block").arg(where));
        }
        out.variables.push_back(std::move(v));
    }
    for (const auto& item : block.value(QLatin1String{"choices"}).toArray()) {
        const auto object = item.toObject();
        auto position = readPoint(object, "position", where);
        if (!position) return std::unexpected{position.error()};
        model::BlockChoice choice{object.value(QLatin1String{"name"}).toString().toStdString(), *position};
        choice.offIn = offIn(object);
        for (const auto& name : object.value(QLatin1String{"parameters"}).toArray()) {
            choice.parameters.push_back(name.toString().toStdString());
        }
        const auto textsOf = [](const QJsonValue& array) {
            std::vector<std::string> texts;
            for (const auto& text : array.toArray()) {
                texts.push_back(text.toString().toStdString());
            }
            return texts;
        };
        choice.texts = textsOf(object.value(QLatin1String{"texts"}));
        for (const auto& line : object.value(QLatin1String{"rows"}).toArray()) {
            model::BlockChoice::Row row{line[QLatin1String{"name"}].toString().toStdString(), {}};
            for (const auto& value : line[QLatin1String{"values"}].toArray()) {
                row.values.push_back(value.toDouble());
            }
            row.texts = textsOf(line[QLatin1String{"texts"}]);
            row.look = static_cast<std::uint32_t>(line[QLatin1String{"look"}].toInteger());
            choice.rows.push_back(std::move(row));
        }
        const auto taken = [&](const std::string& text) { return text.empty() || text == choice.name || out.has(text) || std::ranges::count(choice.texts, text) > 1; };
        if (choice.name.empty() || out.has(choice.name) || std::ranges::any_of(choice.texts, taken)) {
            return fail(said("%1: invalid parameter of a block").arg(where));
        }
        out.choices.push_back(std::move(choice));
    }
    if (block.contains(QLatin1String{"looks"})) {
        const auto object = block.value(QLatin1String{"looks"}).toObject();
        auto position = readPoint(object, "position", where);
        if (!position) return std::unexpected{position.error()};
        model::BlockLooks looks{object.value(QLatin1String{"name"}).toString().toStdString(), *position};
        for (const auto& item : object.value(QLatin1String{"all"}).toArray()) {
            model::BlockLooks::Look look{
                item[QLatin1String{"name"}].toString().toStdString(), static_cast<std::uint32_t>(item[QLatin1String{"bit"}].toInteger())
            };
            if (look.name.empty() || !std::has_single_bit(look.bit) || (looks.bits() & look.bit) != 0
                || std::ranges::contains(looks.all, look.name, &model::BlockLooks::Look::name)) {
                return fail(said("%1: invalid look of a block").arg(where));
            }
            looks.all.push_back(std::move(look));
        }
        if (looks.empty() || looks.name.empty() || out.has(looks.name)) {
            return fail(said("%1: invalid look of a block").arg(where));
        }
        out.looks = std::move(looks);
    }
    if (block.contains(QLatin1String{"alignment"})) {
        const auto object = block.value(QLatin1String{"alignment"}).toObject();
        auto position = readPoint(object, "point", where);
        auto direction = readPoint(object, "direction", where);
        if (!position) return std::unexpected{position.error()};
        if (!direction) return std::unexpected{direction.error()};
        if (direction->length() <= geo::kDefaultEps) {
            return fail(said("%1: invalid parameter of a block").arg(where));
        }
        out.alignment = model::BlockAlignment{*position, direction->normalized(), offIn(object)};
    }
    out.constraints = readConstraints(block);
    out.tidy();
    return out;
}

/// Files older than schema 35 have no annotative objects.
Result<geo::Annotation> readAnnotation(const QJsonObject& object, const QString& where) {
    geo::Annotation annotation;
    std::vector<double> scales;
    for (const auto& scale : object.value(QLatin1String{"scales"}).toArray()) {
        scales.push_back(scale.toDouble());
    }
    annotation.setScales(std::move(scales));
    auto shown = number(object, "shown", where);
    if (!shown) return std::unexpected{shown.error()};
    if (*shown <= 0.0) {
        return fail(said("%1: the annotation scale has to be positive").arg(where));
    }
    annotation.shown = *shown;
    return annotation;
}

Result<model::EntityGeometry> readGeometry(
    const QJsonObject& object, const model::Document& document, const QString& where
) {
    const QString type = object.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("line")) {
        auto start = readPoint(object, "start", where);
        auto end = readPoint(object, "end", where);
        if (!start) return std::unexpected{start.error()};
        if (!end) return std::unexpected{end.error()};
        return geo::LineSegment{*start, *end};
    }
    if (type == QStringLiteral("circle")) {
        auto center = readPoint(object, "center", where);
        auto radius = number(object, "radius", where);
        if (!center) return std::unexpected{center.error()};
        if (!radius) return std::unexpected{radius.error()};
        return geo::Circle{*center, *radius};
    }
    if (type == QStringLiteral("arc")) {
        auto center = readPoint(object, "center", where);
        auto radius = number(object, "radius", where);
        auto start = number(object, "start_angle_rad", where);
        auto end = number(object, "end_angle_rad", where);
        if (!center) return std::unexpected{center.error()};
        if (!radius) return std::unexpected{radius.error()};
        if (!start) return std::unexpected{start.error()};
        if (!end) return std::unexpected{end.error()};
        return geo::Arc{*center, *radius, geo::Angle::fromRadians(*start), geo::Angle::fromRadians(*end)};
    }
    if (type == QStringLiteral("polyline")) {
        auto polyline = readPolyline(object, where);
        if (!polyline) return std::unexpected{polyline.error()};
        return std::move(*polyline);
    }
    if (type == QStringLiteral("point")) {
        auto position = readPoint(object, "position", where);
        if (!position) return std::unexpected{position.error()};
        return geo::Point{*position};
    }
    if (type == QStringLiteral("xline") || type == QStringLiteral("ray")) {
        auto base = readPoint(object, "base", where);
        auto direction = readPoint(object, "direction", where);
        if (!base) return std::unexpected{base.error()};
        if (!direction) return std::unexpected{direction.error()};
        if (direction->length() <= geo::kDefaultEps) {
            return fail(said("%1: a line without a direction").arg(where));
        }
        return geo::ConstructionLine{*base, direction->normalized(), type == QStringLiteral("ray")};
    }
    if (type == QStringLiteral("ellipse")) {
        auto ellipse = readEllipse(object, where);
        if (!ellipse) return std::unexpected{ellipse.error()};
        return *ellipse;
    }
    if (type == QStringLiteral("text")) {
        auto text = readText(object, document, where);
        if (!text) return std::unexpected{text.error()};
        return std::move(*text);
    }
    if (type == QStringLiteral("spline")) {
        auto spline = readSpline(object, where);
        if (!spline) return std::unexpected{spline.error()};
        return std::move(*spline);
    }
    if (type == QStringLiteral("region")) {
        auto loops = readLoops(object, where);
        if (!loops) return std::unexpected{loops.error()};
        return geo::Region{std::move(*loops)};
    }
    if (type == QStringLiteral("hatch")) {
        auto hatch = readHatch(object, where);
        if (!hatch) return std::unexpected{hatch.error()};
        return std::move(*hatch);
    }
    if (type == QStringLiteral("dimension")) {
        auto dimension = readDimension(object, document, where);
        if (!dimension) return std::unexpected{dimension.error()};
        return std::move(*dimension);
    }
    if (type == QStringLiteral("table")) {
        auto table = readTable(object, document, where);
        if (!table) return std::unexpected{table.error()};
        return std::move(*table);
    }
    if (type == QStringLiteral("multiline")) {
        auto line = readMultiline(object, document, where);
        if (!line) return std::unexpected{line.error()};
        return std::move(*line);
    }
    if (type == QStringLiteral("leader")) {
        auto leader = readLeader(object, document, where);
        if (!leader) return std::unexpected{leader.error()};
        return std::move(*leader);
    }
    if (type == QStringLiteral("insert")) {
        auto position = readPoint(object, "position", where);
        auto scaleX = number(object, "scale_x", where);
        auto scaleY = number(object, "scale_y", where);
        auto rotation = number(object, "rotation_rad", where);
        if (!position) return std::unexpected{position.error()};
        if (!scaleX) return std::unexpected{scaleX.error()};
        if (!scaleY) return std::unexpected{scaleY.error()};
        if (!rotation) return std::unexpected{rotation.error()};
        if (geo::isZero(*scaleX) || geo::isZero(*scaleY)) {
            return fail(said("%1: the scale of a block cannot be zero").arg(where));
        }
        const QString name = object.value(QStringLiteral("block")).toString();
        auto block = document.findBlock(name.toStdString());
        if (!block) {
            return fail(QStringLiteral("%1: block \"%2\" does not exist").arg(where, name));
        }
        if (const auto own = object.value(QStringLiteral("lengths")).toArray(); !own.isEmpty()) {
            const auto& known = block->traits.behavior.parameters;
            auto values = model::parameterValues(*block);
            for (const auto& item : own) {
                const auto it = std::ranges::find(known, item[QStringLiteral("name")].toString().toStdString(), &model::BlockParameter::name);
                if (it != known.end()) {
                    values[static_cast<std::size_t>(it - known.begin())] = {
                        item[QStringLiteral("length")].toDouble(), item[QStringLiteral("y")].toDouble()
                    };
                }
            }
            block = model::withValues(block, std::move(values));
        }
        if (const auto look = object.value(QStringLiteral("look")).toString().toStdString(); !look.empty()) {
            const auto& known = block->traits.behavior.looks.all;
            const auto it = std::ranges::find(known, look, &model::BlockLooks::Look::name);
            block = model::withLook(block, it != known.end() ? static_cast<std::size_t>(it - known.begin()) : 0);
        }
        model::Insert insert{std::move(block), *position, *scaleX, *scaleY, geo::Angle::fromRadians(*rotation)};
        for (const auto& item : object.value(QStringLiteral("attributes")).toArray()) {
            const auto tag = item[QStringLiteral("tag")].toString();
            if (tag.isEmpty()) {
                return fail(said("%1: a block attribute without a name").arg(where));
            }
            model::setAttributeValue(insert, tag.toStdString(), item[QStringLiteral("value")].toString().toStdString());
        }
        auto clip = readClip(object, where);
        if (!clip) return std::unexpected{clip.error()};
        insert.clip = std::move(*clip);
        return insert;
    }
    if (type == QStringLiteral("image")) { // the file comes later
        auto position = readPoint(object, "position", where);
        auto bottom = readPoint(object, "bottom", where);
        auto side = readPoint(object, "side", where);
        auto clip = readClip(object, where);
        if (!position) return std::unexpected{position.error()};
        if (!bottom) return std::unexpected{bottom.error()};
        if (!side) return std::unexpected{side.error()};
        if (!clip) return std::unexpected{clip.error()};
        const auto whole = [&](const char* key, int usual) { return object.value(QLatin1String{key}).toInt(usual); };
        model::RasterImage image;
        image.page = whole("page", 0);
        image.pixelsWide = whole("pixels_wide", 0);
        image.pixelsHigh = whole("pixels_high", 0);
        image.position = *position;
        image.u = *bottom;
        image.v = *side;
        image.brightness = whole("brightness", model::RasterImage::kNormal);
        image.contrast = whole("contrast", model::RasterImage::kNormal);
        image.fade = whole("fade", 0);
        image.transparent = !object.value(QLatin1String{"opaque"}).toBool();
        image.clip = std::move(*clip);
        return image;
    }
    if (type == QStringLiteral("sheet_view")) {
        auto center = readPoint(object, "center", where);
        auto viewCenter = readPoint(object, "view_center", where);
        auto width = number(object, "width", where);
        auto height = number(object, "height", where);
        auto scale = number(object, "scale", where);
        if (!center) return std::unexpected{center.error()};
        if (!viewCenter) return std::unexpected{viewCenter.error()};
        if (!width) return std::unexpected{width.error()};
        if (!height) return std::unexpected{height.error()};
        if (!scale) return std::unexpected{scale.error()};
        if (*width <= 0.0 || *height <= 0.0 || *scale <= 0.0) {
            return fail(said("%1: the sizes and the scale of a viewport have to be positive").arg(where));
        }
        model::SheetView view{*center, *width, *height, *viewCenter, *scale};
        auto clip = readPoints(object, "clip", where);
        if (!clip) return std::unexpected{clip.error()};
        if (!clip->empty()) {
            if (!geo::isSimpleOutline(*clip)) {
                return fail(said("%1: invalid clip boundary").arg(where));
            }
            std::ranges::for_each(*clip, [&](geo::Vec2& p) { p += *center; });
            view = view.clippedTo(*clip);
        }
        for (const auto& layer : object.value(QStringLiteral("frozen_layers")).toArray()) {
            const auto value = layer.toInteger(0);
            if (value <= 0) {
                return fail(said("%1: invalid list of layers frozen in a viewport").arg(where));
            }
            view.frozenLayers.push_back(model::LayerId{static_cast<std::uint64_t>(value)});
        }
        std::ranges::sort(view.frozenLayers, {}, &model::LayerId::value);
        for (const auto& item : object.value(QStringLiteral("layer_looks")).toArray()) {
            const auto source = item.toObject();
            const auto lookWhere = where + QStringLiteral(".layer_looks");
            const auto layer = source.value(QStringLiteral("layer")).toInteger(0);
            auto style = readLineStyle(source, document, {}, lookWhere);
            if (!style) return std::unexpected{style.error()};
            if (layer <= 0) {
                return fail(said("%1: invalid look of a layer in a viewport").arg(where));
            }
            model::LayerLook look{model::LayerId{static_cast<std::uint64_t>(layer)}, {}, {}, {}};
            if (source.contains(QStringLiteral("color"))) {
                auto its = readColor(source, lookWhere);
                if (!its) return std::unexpected{its.error()};
                if (its->byLayer || its->byBlock) {
                    return fail(said("%1: invalid look of a layer in a viewport").arg(where));
                }
                look.color = *its;
            }
            if (!style->linetype.isByLayer()) {
                look.linetype = style->linetype;
            }
            if (!style->lineweight.isByLayer()) {
                look.lineweight = style->lineweight;
            }
            view.setLook(look);
        }
        return view;
    }
    return fail(said("%1: unknown object type \"%2\"").arg(where, type));
}

/// Null for anything odd: links only say what follows what, so a drawing is
/// complete without them.
std::shared_ptr<const model::Links> readLinks(const QJsonObject& object) {
    const auto count = [](const QJsonValue& value) {
        const double number = value.toDouble();
        return number >= 1.0 && number < 9e15 ? static_cast<std::uint64_t>(number) : std::uint64_t{0};
    };
    auto links = std::make_shared<model::Links>();
    bool any = false;
    const auto points = object.value(QLatin1String{"points"}).toArray();
    for (std::size_t i = 0; i < links->points.size(); ++i) {
        const auto item = points.at(static_cast<qsizetype>(i)).toObject();
        const auto spot = std::ranges::find(kSpots, item.value(QLatin1String{"spot"}).toString(), [](const char* name) {
            return QString::fromLatin1(name);
        });
        const model::EntityId target{count(item.value(QLatin1String{"object"}))};
        if (spot == kSpots.end() || !target.isValid()) {
            continue;
        }
        links->points[i] = model::Anchor{
            target, static_cast<model::AnchorSpot>(spot - kSpots.begin()),
            static_cast<std::size_t>(count(item.value(QLatin1String{"index"}))),
            static_cast<std::size_t>(count(item.value(QLatin1String{"count"}))),
            model::EntityId{count(item.value(QLatin1String{"other"}))}, item.value(QLatin1String{"backwards"}).toBool()
        };
        any = true;
    }
    if (object.contains(QLatin1String{"through"})) {
        const auto seen = object.value(QLatin1String{"through"}).toObject();
        const auto center = readPoint(seen, "center", {});
        const auto viewCenter = readPoint(seen, "view_center", {});
        const double scale = seen.value(QLatin1String{"scale"}).toDouble();
        const model::EntityId view{count(seen.value(QLatin1String{"view"}))};
        if (!center || !viewCenter || !(scale > 0.0) || !view.isValid()) {
            return nullptr;
        }
        auto& through = links->through.emplace();
        through.view = view;
        through.as.center = *center;
        through.as.viewCenter = *viewCenter;
        through.as.scale = scale;
    }
    if (object.contains(QLatin1String{"centred"})) {
        const auto item = object.value(QLatin1String{"centred"}).toObject();
        const auto distance = [&](const char* key) { return item.value(QLatin1String{key}).toDouble(); };
        const model::Centred at{model::EntityId{count(item.value(QLatin1String{"round"}))}, distance("radius"), distance("start"), distance("end")};
        if (at.round.isValid() && at.radius > 0.0 && at.start >= 0.0 && at.end >= 0.0) {
            links->centred = at;
            any = true;
        }
    }
    if (const model::EntityId frame{count(object.value(QLatin1String{"frame"}))}; frame.isValid()) {
        links->frame = frame;
        any = true;
    }
    for (const auto& item : object.value(QLatin1String{"crossed"}).toArray()) {
        if (const model::EntityId id{count(item)}; id.isValid()) {
            links->crossed.push_back(id);
            any = true;
        }
    }
    std::ranges::sort(links->crossed);
    if (object.contains(QLatin1String{"slope"})) {
        const auto edges = object.value(QLatin1String{"slope"}).toObject();
        const model::SlopeEdges slope{
            model::EntityId{count(edges.value(QLatin1String{"top"}))}, model::EntityId{count(edges.value(QLatin1String{"foot"}))}
        };
        if (slope.top.isValid() && slope.foot.isValid()) {
            links->slope = slope;
            any = true;
        }
    }
    for (const auto& id : object.value(QLatin1String{"boundary"}).toArray()) {
        if (const auto value = count(id); value != 0) {
            links->boundary.push_back(model::EntityId{value});
            any = true;
        }
    }
    std::ranges::sort(links->boundary);
    links->outlines = object.value(QLatin1String{"outlines"}).toBool();
    if (const auto box = object.value(QLatin1String{"reach"}).toArray(); box.size() == 4) {
        links->reach = {{box[0].toDouble(), box[1].toDouble()}, {box[2].toDouble(), box[3].toDouble()}};
    }
    return any ? links : nullptr;
}

/// Since schema 63.
model::ObjectDataPtr readObjectData(const QJsonObject& sets) {
    model::ObjectData data;
    for (auto set = sets.begin(); set != sets.end(); ++set) {
        const auto name = set.key().toStdString();
        if (!model::isValidDataName(name)) {
            continue;
        }
        auto& values = data.sets[name];
        const auto its = set.value().toObject();
        for (auto one = its.begin(); one != its.end(); ++one) {
            auto field = one.key().toStdString();
            auto value = one.value().toString().toStdString();
            if (model::isValidDataName(field) && !value.empty()) {
                values.emplace(std::move(field), std::move(value));
            }
        }
    }
    return data.sets.empty() ? nullptr : std::make_shared<const model::ObjectData>(std::move(data));
}

Result<model::Entity> readEntity(const QJsonObject& object, const model::Document& document, const QString& where) {
    auto style = readLineStyle(object, document, {}, where);
    auto scale = readLinetypeScale(object, where);
    if (!style) return std::unexpected{style.error()};
    if (!scale) return std::unexpected{scale.error()};
    auto entityId = id(object, "id", where);
    auto layerId = id(object, "layer", where);
    auto entityColor = readColor(object, where);
    auto geometry = readGeometry(object, document, where);
    if (!entityId) return std::unexpected{entityId.error()};
    if (!layerId) return std::unexpected{layerId.error()};
    if (!entityColor) return std::unexpected{entityColor.error()};
    if (!geometry) return std::unexpected{geometry.error()};
    if (auto* target = model::annotationOf(*geometry); target != nullptr && object.contains(QLatin1String{"annotation"})) {
        auto annotation = readAnnotation(object.value(QLatin1String{"annotation"}).toObject(), where);
        if (!annotation) return std::unexpected{annotation.error()};
        *target = std::move(*annotation);
    }

    model::Entity entity;
    entity.id = model::EntityId{*entityId};
    entity.layerId = model::LayerId{*layerId};
    entity.color = *entityColor;
    entity.geometry = std::move(*geometry);
    entity.linetype = style->linetype;
    entity.lineweight = style->lineweight;
    entity.linetypeScale = *scale;
    entity.hiddenIn = static_cast<std::uint32_t>(object.value(QLatin1String{"hidden_in"}).toInteger()); // since schema 38
    if (object.contains(QLatin1String{"draw_key"})) {
        auto key = id(object, "draw_key", where);
        if (!key) return std::unexpected{key.error()};
        entity.drawKey = *key;
    }
    entity.ordered = object.value(QLatin1String{"ordered"}).toBool();
    if (object.contains(QLatin1String{"space"})) {
        auto space = id(object, "space", where);
        if (!space) return std::unexpected{space.error()};
        entity.space = model::SpaceId{*space};
    }
    if (model::canBeLinked(entity.geometry) && object.contains(QLatin1String{"links"})) {
        entity.links = readLinks(object.value(QLatin1String{"links"}).toObject());
    }
    if (const auto link = object.value(QLatin1String{"hyperlink"}).toObject(); !link.isEmpty()) { // since schema 53
        const auto text = [&](const char* key) { return link.value(QLatin1String{key}).toString().toStdString(); };
        if (model::Hyperlink read{text("address"), text("place"), text("description")}; read.isSet()) {
            entity.hyperlink = std::make_shared<const model::Hyperlink>(std::move(read));
        }
    }
    entity.data = readObjectData(object.value(QLatin1String{"data"}).toObject());
    return entity;
}

/// Since schema 63. What cannot be read is left out: the drawing is worth more.
void readDataSets(const QJsonObject& root, model::Document& document) {
    std::vector<model::DataSet> sets;
    for (const auto& value : root.value(QLatin1String{"data_sets"}).toArray()) {
        const auto object = value.toObject();
        model::DataSet set{object.value(QLatin1String{"name"}).toString().toStdString(), {}};
        for (const auto& one : object.value(QLatin1String{"fields"}).toArray()) {
            const auto described = one.toObject();
            model::DataField field{
                described.value(QLatin1String{"name"}).toString().toStdString(),
                model::dataKindOf(described.value(QLatin1String{"kind"}).toString().toStdString()), {}
            };
            for (const auto& option : described.value(QLatin1String{"options"}).toArray()) {
                field.options.push_back(option.toString().toStdString());
            }
            set.fields.push_back(std::move(field));
        }
        sets.push_back(std::move(set));
    }
    document.setDataSets(std::move(sets));
    model::completeDataSets(document);
}

constexpr std::array<std::pair<std::string_view, model::MapLayer::Source>, 4> kMapSources{{
    {"wms", model::MapLayer::Source::Wms}, {"wmts", model::MapLayer::Source::Wmts}, {"tiles", model::MapLayer::Source::Tiles}, {"wfs", model::MapLayer::Source::Wfs}
}};

/// Since schema 68.
void readNotes(const QJsonObject& root, model::Document& document, const std::filesystem::path& folder) {
    std::vector<model::Note> notes;
    std::set<std::uint64_t> taken;
    for (const auto& value : root.value(QLatin1String{"notes"}).toArray()) {
        const auto object = value.toObject();
        const auto text = [&](const char* key) { return object.value(QLatin1String{key}).toString().toStdString(); };
        const auto number = [&](const QJsonValue& its) { return static_cast<std::uint64_t>(std::clamp(its.toDouble(), 0.0, 9007199254740992.0)); };
        model::Note note{.number = number(object.value(QLatin1String{"number"})), .text = text("text"), .picture = readFile(object, folder)};
        for (const auto& id : object.value(QLatin1String{"objects"}).toArray()) {
            note.objects.push_back(model::EntityId{number(id)});
        }
        note.space = model::SpaceId{number(object.value(QLatin1String{"space"}))};
        const auto place = object.value(QLatin1String{"place"}).toArray();
        note.place = {place.at(0).toDouble(), place.at(1).toDouble()};
        const auto state = std::ranges::find(model::kNoteStateNames, text("state"));
        note.state = state != model::kNoteStateNames.end() ? static_cast<model::NoteState>(state - model::kNoteStateNames.begin()) : model::NoteState::Open;
        note.author = text("author");
        note.written = text("written");
        const bool hasSpace = note.space.isModel() || std::ranges::contains(document.layouts(), note.space, &model::Layout::id);
        if (!hasSpace) {
            note.space = {};
        }
        if (note.number == 0 || !taken.insert(note.number).second) { // two people wrote one in two versions, now made into one
            note.number = 0;
        }
        notes.push_back(std::move(note));
    }
    for (auto& note : notes) {
        if (note.number == 0) {
            note.number = model::nextNoteNumber(notes);
        }
    }
    if (!notes.empty()) {
        document.setNotes(std::move(notes));
    }
}

QJsonArray notesArray(const std::vector<model::Note>& notes, const std::filesystem::path& folder) {
    QJsonArray out;
    for (const auto& note : notes) {
        QJsonArray objects;
        for (const auto id : note.objects) {
            objects.append(idValue(id.value));
        }
        QJsonObject object{
            {"number", idValue(note.number)}, {"objects", objects}, {"place", point(note.place)}, {"text", qstr(note.text)},
            {"state", qstr(std::string{model::kNoteStateNames[static_cast<std::size_t>(note.state)]})}, {"written", qstr(note.written)},
        };
        if (!note.space.isModel()) {
            object.insert("space", idValue(note.space.value));
        }
        if (!note.picture.empty()) {
            insertFile(object, note.picture, folder);
        }
        if (!note.author.empty()) {
            object.insert("author", qstr(note.author));
        }
        out.append(object);
    }
    return out;
}

/// Since schema 67.
void readMapContents(const QJsonObject& root, model::Document& document, const std::filesystem::path& folder) {
    const auto map = root.value(QLatin1String{"map"}).toObject();
    model::MapContents contents;
    for (const auto& value : map.value(QLatin1String{"layers"}).toArray()) {
        const auto object = value.toObject();
        const auto text = [&](const char* key) { return object.value(QLatin1String{key}).toString().toStdString(); };
        const auto known = std::ranges::find(kMapSources, text("source"), &std::pair<std::string_view, model::MapLayer::Source>::first);
        const auto source = known != kMapSources.end() ? known->second : model::MapLayer::Source::File;
        const bool isFile = source == model::MapLayer::Source::File;
        model::MapLayer layer{.name = text("name"), .file = isFile ? readFile(object, folder) : text("address"), .table = text("table"), .system = text("system")};
        layer.source = source;
        layer.style = text("style");
        layer.fade = std::clamp(object.value(QLatin1String{"fade"}).toInt(), 0, model::MapLayer::kMostFade);
        layer.visible = object.value(QLatin1String{"visible"}).toBool(true);
        const auto rgb = object.value(QLatin1String{"color"}).toArray();
        const auto part = [&](int i) { return static_cast<std::uint8_t>(std::clamp(rgb.at(i).toInt(), 0, 255)); };
        if (rgb.size() == 3) {
            layer.color = {part(0), part(1), part(2)};
        }
        if (!layer.file.empty()) {
            contents.layers.push_back(std::move(layer));
        }
    }
    if (const auto area = map.value(QLatin1String{"area"}).toArray(); area.size() == 4) {
        const geo::BoundingBox box{{area.at(0).toDouble(), area.at(1).toDouble()}, {area.at(2).toDouble(), area.at(3).toDouble()}};
        if (box.isValid()) {
            contents.area = box;
        }
    }
    if (!contents.empty()) {
        document.setMapContents(std::move(contents));
    }
}

QJsonObject mapObject(const model::MapContents& contents, const std::filesystem::path& folder) {
    QJsonArray layers;
    for (const auto& layer : contents.layers) {
        QJsonObject object{{"name", qstr(layer.name)}, {"color", QJsonArray{layer.color.r, layer.color.g, layer.color.b}}};
        if (layer.isFile()) {
            insertFile(object, layer.file, folder);
        } else {
            const auto source = std::ranges::find(kMapSources, layer.source, &std::pair<std::string_view, model::MapLayer::Source>::second);
            object.insert("source", qstr(std::string{source->first}));
            object.insert("address", qstr(layer.file));
        }
        if (!layer.style.empty()) {
            object.insert("style", qstr(layer.style));
        }
        if (layer.fade != 0) {
            object.insert("fade", layer.fade);
        }
        if (!layer.table.empty()) {
            object.insert("table", qstr(layer.table));
        }
        if (!layer.system.empty()) {
            object.insert("system", qstr(layer.system));
        }
        if (!layer.visible) {
            object.insert("visible", false);
        }
        layers.append(object);
    }
    QJsonObject out{{"layers", layers}};
    if (const auto& area = contents.area) {
        out.insert("area", QJsonArray{area->min.x, area->min.y, area->max.x, area->max.y});
    }
    return out;
}

Result<QJsonArray> array(const QJsonObject& object, const char* key) {
    auto value = field(object, key, said("file"));
    if (!value) {
        return std::unexpected{value.error()};
    }
    if (!value->isArray()) {
        return fail(said("file: \"%1\" is not a list").arg(QLatin1String{key}));
    }
    return value->toArray();
}

/// Since schema 62. What a group cannot be read from is left out: the objects are worth more.
void readGroups(const QJsonObject& root, model::Document& document) {
    for (const auto& value : root.value(QLatin1String{"groups"}).toArray()) {
        const auto object = value.toObject();
        const auto group = std::make_shared<const model::ObjectGroup>(
            object.value(QLatin1String{"name"}).toString().toStdString(), object.value(QLatin1String{"description"}).toString().toStdString()
        );
        for (const auto& member : object.value(QLatin1String{"objects"}).toArray()) {
            const auto* known = document.findEntity(model::EntityId{member.toVariant().toULongLong()});
            if (known != nullptr && !known->group) {
                auto entity = *known;
                entity.group = group;
                document.updateEntity(entity);
            }
        }
    }
}

/// Older files have no layouts.
Result<void> readLayouts(const QJsonObject& root, model::Document& document) {
    std::vector<model::Layout> layouts;
    const auto list = root.value(QLatin1String{"layouts"}).toArray();
    for (qsizetype i = 0; i < list.size(); ++i) {
        const auto object = list[i].toObject();
        const auto where = QStringLiteral("layouts[%1]").arg(i);
        auto layoutId = id(object, "id", where);
        auto width = number(object, "width", where);
        auto height = number(object, "height", where);
        auto margin = number(object, "margin", where);
        if (!layoutId) return std::unexpected{layoutId.error()};
        if (!width) return std::unexpected{width.error()};
        if (!height) return std::unexpected{height.error()};
        if (!margin) return std::unexpected{margin.error()};
        model::Layout layout;
        layout.id = model::SpaceId{*layoutId};
        layout.name = object.value(QLatin1String{"name"}).toString().toStdString();
        layout.width = *width;
        layout.height = *height;
        layout.margin = *margin;
        layout.monochrome = object.value(QLatin1String{"monochrome"}).toBool();
        const bool repeated = std::ranges::any_of(layouts, [&](const auto& l) {
            return l.id == layout.id || l.name == layout.name;
        });
        if (layout.id.isModel() || layout.name.empty() || repeated || *width <= 0.0 || *height <= 0.0 || *margin < 0.0) {
            return fail(said("%1: invalid layout").arg(where));
        }
        layouts.push_back(std::move(layout));
    }
    document.setLayouts(std::move(layouts));
    return {};
}

/// Older files have none. Layers deleted since are left out.
Result<void> readLayerStates(const QJsonObject& root, model::Document& document) {
    std::vector<model::LayerState> states;
    const auto list = root.value(QLatin1String{"layer_states"}).toArray();
    for (qsizetype i = 0; i < list.size(); ++i) {
        const auto where = QStringLiteral("layer_states[%1]").arg(i);
        const auto object = list[i].toObject();
        model::LayerState state;
        state.name = object.value(QLatin1String{"name"}).toString().toStdString();
        state.description = object.value(QLatin1String{"description"}).toString().toStdString();
        if (state.name.empty() || std::ranges::contains(states, state.name, &model::LayerState::name)) {
            return fail(said("%1: a layer state needs a name of its own").arg(where));
        }
        auto active = id(object, "active_layer", where);
        auto layers = array(object, "layers");
        if (!active) return std::unexpected{active.error()};
        if (!layers) return std::unexpected{layers.error()};
        state.active = model::LayerId{*active};
        for (qsizetype j = 0; j < layers->size(); ++j) {
            auto layer = readLayer((*layers)[j].toObject(), document, QStringLiteral("%1.layers[%2]").arg(where).arg(j));
            if (!layer) return std::unexpected{layer.error()};
            if (document.findLayer(layer->id) != nullptr) {
                state.layers.push_back(std::move(*layer));
            }
        }
        states.push_back(std::move(state));
    }
    document.setLayerStates(std::move(states));
    return {};
}

Result<model::Document> readDocument(const QJsonObject& root, const std::filesystem::path& folder) {
    if (const auto format = root.value(QStringLiteral("format")).toString();
        format != qstr(kFormatName) && format != qstr(kOldFormatName)) {
        return fail(said("This is not a PongoCAD drawing"));
    }
    auto version = number(root, "schema_version", said("file"));
    if (!version) {
        return std::unexpected{version.error()};
    }
    if (*version > static_cast<double>(kCurrentSchemaVersion)) {
        return fail(said("The file was saved by a newer version of PongoCAD (format %1, supported %2)")
                        .arg(*version)
                        .arg(kCurrentSchemaVersion));
    }

    auto layersJson = array(root, "layers");
    auto entitiesJson = array(root, "entities");
    if (!layersJson) return std::unexpected{layersJson.error()};
    if (!entitiesJson) return std::unexpected{entitiesJson.error()};

    // Layers and entities name their linetypes and styles, so those come first.
    model::Document document;
    if (auto linetypes = readLinetypes(root, document); !linetypes) {
        return std::unexpected{linetypes.error()};
    }
    if (auto styles = readTextStyles(root, document); !styles) { // dimension styles name them
        return std::unexpected{styles.error()};
    }
    if (auto styles = readTableStyles(root, document); !styles) {
        return std::unexpected{styles.error()};
    }
    if (auto styles = readDimensionStyles(root, document); !styles) {
        return std::unexpected{styles.error()};
    }
    if (auto styles = readLeaderStyles(root, document); !styles) {
        return std::unexpected{styles.error()};
    }
    if (auto styles = readMultilineStyles(root, document); !styles) {
        return std::unexpected{styles.error()};
    }
    readImageSettings(root, document);
    if (auto read = readPointsAndScales(root, document); !read) {
        return std::unexpected{read.error()};
    }

    std::vector<model::Layer> layers;
    for (qsizetype i = 0; i < layersJson->size(); ++i) {
        auto layer = readLayer((*layersJson)[i].toObject(), document, QStringLiteral("layers[%1]").arg(i));
        if (!layer) {
            return std::unexpected{layer.error()};
        }
        layers.push_back(std::move(*layer));
    }
    if (layers.empty()) {
        return fail(said("A drawing needs at least one layer"));
    }
    const auto hasLayer = [&layers](std::uint64_t layerId) {
        return std::ranges::any_of(layers, [layerId](const model::Layer& l) { return l.id.value == layerId; });
    };

    const auto readEntities = [&](const QJsonArray& list, const QString& path) -> Result<std::vector<model::Entity>> {
        std::vector<model::Entity> entities;
        entities.reserve(static_cast<std::size_t>(list.size()));
        for (qsizetype i = 0; i < list.size(); ++i) {
            const QString where = QStringLiteral("%1[%2]").arg(path).arg(i);
            auto entity = readEntity(list[i].toObject(), document, where);
            if (!entity) {
                return std::unexpected{entity.error()};
            }
            if (!hasLayer(entity->layerId.value)) {
                return fail(QStringLiteral("%1: layer %2 does not exist").arg(where).arg(entity->layerId.value));
            }
            if (!entities.empty() && entity->id.value <= entities.back().id.value) {
                return fail(said("%1: object identifiers have to increase").arg(where));
            }
            if (auto* image = std::get_if<model::RasterImage>(&entity->geometry)) {
                image->file = readFile(list[i].toObject(), folder);
                if (!image->isValid()) {
                    return fail(QStringLiteral("%1: invalid image").arg(where));
                }
            }
            entities.push_back(std::move(*entity));
        }
        return entities;
    };

    // A block comes after those it contains. Older files have none.
    const auto blocks = root.value(QLatin1String{"blocks"}).toArray();
    for (qsizetype i = 0; i < blocks.size(); ++i) {
        const auto object = blocks[i].toObject();
        const auto where = QStringLiteral("blocks[%1]").arg(i);
        const auto name = object.value(QLatin1String{"name"}).toString().toStdString();
        auto base = readPoint(object, "base", where);
        auto contents = readEntities(object.value(QLatin1String{"entities"}).toArray(), where + ".entities");
        if (!base) return std::unexpected{base.error()};
        if (!contents) return std::unexpected{contents.error()};
        model::BlockTraits traits;
        traits.description = object.value(QLatin1String{"description"}).toString().toStdString();
        traits.insertUnit = object.value(QLatin1String{"unit"}).toInt();
        traits.uniformScale = object.value(QLatin1String{"uniform_scale"}).toBool();
        traits.explodable = object.value(QLatin1String{"explodable"}).toBool(true);
        traits.annotative = object.value(QLatin1String{"annotative"}).toBool();
        auto behavior = readBehavior(object, where);
        if (!behavior) return std::unexpected{behavior.error()};
        traits.behavior = std::move(*behavior);
        const auto isIts = [sign = object.value(QLatin1String{"sign"}).toString()](const char* name) { return sign == QLatin1String{name}; };
        if (const auto known = std::ranges::find_if(kSignNames, isIts); known != kSignNames.end()) {
            traits.sign = static_cast<model::SignKind>(known - kSignNames.begin());
        }
        traits.file = readFile(object, folder);
        traits.explodable = traits.explodable && traits.file.empty();
        if (!model::DrawingUnits{.insertUnit = traits.insertUnit}.isValid()) {
            return fail(said("%1: unknown block unit").arg(where));
        }
        if (document.findBlock(name) || !document.defineBlock(model::makeBlock(name, *base, std::move(*contents), std::move(traits)))) {
            return fail(said("%1: invalid block definition").arg(where));
        }
    }
    auto entities = readEntities(*entitiesJson, QStringLiteral("entities"));
    if (!entities) return std::unexpected{entities.error()};

    auto activeLayer = id(root, "active_layer", said("file"));
    auto activeColor = readColor(root.value(QStringLiteral("active")).toObject(), QStringLiteral("active"));
    if (!activeLayer) return std::unexpected{activeLayer.error()};
    if (!hasLayer(*activeLayer)) {
        return fail(said("file: active layer %1 does not exist").arg(*activeLayer));
    }
    if (!activeColor) return std::unexpected{activeColor.error()};
    const QJsonObject active = root.value(QStringLiteral("active")).toObject();
    auto activeStyle = readLineStyle(active, document, {}, QStringLiteral("active"));
    auto scale = readLinetypeScale(root, said("file"));
    if (!activeStyle) return std::unexpected{activeStyle.error()};
    if (!scale) return std::unexpected{scale.error()};

    document.setName(root.value(QStringLiteral("name")).toString().toStdString());
    document.setLayers(std::move(layers), model::LayerId{*activeLayer});
    if (auto states = readLayerStates(root, document); !states) {
        return std::unexpected{states.error()};
    }
    if (auto layouts = readLayouts(root, document); !layouts) {
        return std::unexpected{layouts.error()};
    }
    for (auto& entity : *entities) {
        const bool onSheet = !entity.space.isModel();
        if (auto* view = std::get_if<model::SheetView>(&entity.geometry)) { // of layers deleted since
            std::erase_if(view->frozenLayers, [&](auto layer) { return document.findLayer(layer) == nullptr; });
            std::erase_if(view->looks, [&](const auto& look) { return document.findLayer(look.layer) == nullptr; });
        }
        if (onSheet && document.findLayout(entity.space) == nullptr) {
            return fail(said("object %1: the layout does not exist").arg(entity.id.value));
        }
        if (!onSheet && std::holds_alternative<model::SheetView>(entity.geometry)) {
            return fail(said("object %1: the viewport is outside a layout").arg(entity.id.value));
        }
    }
    document.restoreEntities(*entities);
    auto measured = readBehavior(root.value(QLatin1String{"parameters"}).toObject(), said("file")); // since schema 50
    if (!measured) return std::unexpected{measured.error()};
    model::BlockBehavior ties;
    ties.parameters = std::move(measured->parameters);
    ties.variables = std::move(measured->variables);
    std::erase_if(ties.parameters, [](const auto& p) { return !p.measure; });
    ties.constraints = readConstraints(root); // since schema 49
    model::dropBroken(ties, model::lookupIn(document));
    model::measureAll(ties, model::lookupIn(document));
    document.setTies(std::move(ties));
    document.setActiveColor(*activeColor);
    document.setLineSettings({activeStyle->linetype, activeStyle->lineweight, *scale});
    if (const auto value = root.value(QStringLiteral("units")); !value.isUndefined()) {
        const auto object = value.toObject();
        const model::DrawingUnits units{
            static_cast<model::LengthFormat>(object.value(QStringLiteral("length")).toInt(-1)),
            object.value(QStringLiteral("length_precision")).toInt(-1),
            static_cast<model::AngleFormat>(object.value(QStringLiteral("angle")).toInt(-1)),
            object.value(QStringLiteral("angle_precision")).toInt(-1),
            object.value(QStringLiteral("clockwise")).toBool(),
            object.value(QStringLiteral("zero_direction")).toDouble(),
            object.value(QStringLiteral("insert")).toInt(-1)
        };
        if (!units.isValid()) {
            return fail(said("invalid drawing units"));
        }
        document.setUnits(units);
    }
    if (const auto value = root.value(QStringLiteral("annotation")); !value.isUndefined()) {
        const auto object = value.toObject();
        auto shown = number(object, "scale", QStringLiteral("annotation"));
        if (!shown) return std::unexpected{shown.error()};
        if (*shown <= 0.0) {
            return fail(said("%1: the annotation scale has to be positive").arg(QStringLiteral("annotation")));
        }
        document.setAnnotation({
            *shown, object.value(QStringLiteral("all_visible")).toBool(true), object.value(QStringLiteral("add_scales")).toBool()
        });
    }
    if (const auto value = root.value(QStringLiteral("project")); !value.isUndefined()) {
        const auto object = value.toObject();
        const auto text = [&](const char* key) { return object.value(QString::fromLatin1(key)).toString().toStdString(); };
        model::ProjectSettings project{text("title"), text("author"), text("notes"), {}, {}};
        for (const auto& [key, target] : {std::pair{"background", &project.background}, std::pair{"grid", &project.grid}}) {
            const auto name = QString::fromLatin1(key);
            if (!object.contains(name)) {
                continue;
            }
            const auto rgb = readColor(QJsonObject{{QStringLiteral("color"), object.value(name)}}, said("drawing properties"));
            if (!rgb) {
                return std::unexpected{rgb.error()};
            }
            *target = geo::Rgb{rgb->r, rgb->g, rgb->b};
        }
        document.setProject(std::move(project));
    }
    model::UcsState ucs; // since schema 45
    if (const auto value = root.value(QStringLiteral("ucs")); !value.isUndefined()) {
        const auto read = readUcs(value.toObject(), QStringLiteral("ucs"));
        if (!read) return std::unexpected{read.error()};
        ucs.current = *read;
    }
    for (const auto& value : root.value(QStringLiteral("named_ucs")).toArray()) {
        const auto object = value.toObject();
        const auto name = object.value(QStringLiteral("name")).toString();
        const auto read = readUcs(object, QStringLiteral("named_ucs"));
        if (!read) return std::unexpected{read.error()};
        if (!name.isEmpty()) {
            ucs.named.push_back({name.toStdString(), *read});
        }
    }
    document.setUcsState(std::move(ucs));
    if (const auto value = root.value(QStringLiteral("view_rotation")); !value.isUndefined()) { // since schema 47
        const auto level = number(root, "view_rotation", QStringLiteral("view_rotation"));
        if (!level) return std::unexpected{level.error()};
        document.setViewRotation(geo::Angle::fromRadians(*level));
    }
    std::vector<model::NamedView> views; // since schema 52
    for (const auto& value : root.value(QStringLiteral("named_views")).toArray()) {
        auto view = readView(value.toObject(), QStringLiteral("named_views"));
        if (!view) return std::unexpected{view.error()};
        views.push_back(std::move(*view));
    }
    if (!views.empty()) {
        document.setNamedViews(std::move(views));
    }
    auto parts = readScreenParts(root.value(QStringLiteral("screen_parts")).toArray(), QStringLiteral("screen_parts")); // since schema 61
    if (!parts) return std::unexpected{parts.error()};
    document.setScreenParts(std::move(*parts));
    std::vector<model::NamedScreenParts> named;
    for (const auto& value : root.value(QStringLiteral("named_screen_parts")).toArray()) {
        const auto object = value.toObject();
        auto saved = readScreenParts(object.value(QStringLiteral("parts")).toArray(), QStringLiteral("named_screen_parts"));
        if (!saved) return std::unexpected{saved.error()};
        const auto name = object.value(QStringLiteral("name")).toString().toStdString();
        if (!name.empty() && !saved->empty()) {
            named.push_back({name, std::move(*saved)});
        }
    }
    if (!named.empty()) {
        document.setNamedScreenParts(std::move(named));
    }
    readGroups(root, document);
    readDataSets(root, document);
    readMapContents(root, document, folder);
    readNotes(root, document, folder);
    if (const auto system = root.value(QLatin1String{"coordinate_system"}).toObject(); !system.isEmpty()) { // since schema 66
        document.setCoordinateSystem({system.value(QLatin1String{"code"}).toString().toStdString(), system.value(QLatin1String{"name"}).toString().toStdString()});
    }
    return document;
}

} // namespace

namespace {

/// Views of removed layouts are kept only for undo.
bool hasPlace(const model::Document& document, const model::NamedView& view) {
    return view.space.isModel() || document.findLayout(view.space) != nullptr;
}

/// Others than readLeaderStyles() gives to a file without them.
bool hasOwnLeaderStyles(const model::Document& document) {
    const auto& styles = document.leaderStyles().styles;
    return styles.size() != 1 || styles.front() != geo::firstLeaderStyle(document.currentDimensionStyle());
}

/// The oldest version that can hold the drawing, so that older programs open
/// whatever they would understand.
std::uint32_t neededVersion(const model::Document& document) {
    std::uint32_t needed = 14;
    const auto look = [&](const auto& entities) {
        for (const auto& entity : entities) {
            if (entity.hyperlink) {
                needed = std::max(needed, 53U);
            }
            if (entity.group) {
                needed = std::max(needed, 62U);
            }
            if (entity.data) {
                needed = std::max(needed, 63U);
            }
            if (entity.links && (entity.links->centred || entity.links->frame.isValid() || !entity.links->crossed.empty())) {
                needed = std::max(needed, 60U);
            }
            if (std::holds_alternative<model::Multiline>(entity.geometry)) {
                needed = std::max(needed, 59U);
            }
            if (const auto* leader = std::get_if<geo::Leader>(&entity.geometry)) { // with a style of its own kind
                needed = std::max(needed, leader->branches.empty() ? 54U : 58U);
            }
            if (const auto* image = std::get_if<model::RasterImage>(&entity.geometry); image != nullptr && !image->transparent) {
                needed = std::max(needed, 58U);
            }
            if (const auto* view = std::get_if<model::SheetView>(&entity.geometry); view != nullptr && view->isClipped()) {
                needed = std::max(needed, 58U);
            }
            if (entity.drawKey != 0 || entity.ordered) {
                needed = std::max(needed, 19U);
            }
            const auto* dimension = std::get_if<geo::Dimension>(&entity.geometry);
            if ((dimension != nullptr && !geo::isClose(dimension->viewFactor, 1.0)) || (entity.links && entity.links->through)) {
                needed = std::max(needed, 23U);
            }
            if (dimension != nullptr && dimension->kind > geo::DimensionKind::Angular) {
                needed = std::max(needed, 56U);
            }
            if (dimension != nullptr && (dimension->textAngle || dimension->slant.radians() != 0.0 || !dimension->breaks.empty())) {
                needed = std::max(needed, 57U);
            }
            if (dimension != nullptr && dimension->level.radians() != 0.0) {
                needed = std::max(needed, 46U);
            }
            if (model::hasDataFields(entity.geometry)) {
                needed = std::max(needed, 64U);
            }
            if (model::hasFields(entity.geometry)) {
                needed = std::max(needed, 48U);
            }
            if (const auto* line = std::get_if<geo::Polyline>(&entity.geometry); line != nullptr && geo::isWide(*line)) {
                needed = std::max(needed, 51U);
            }
            if (const auto* text = std::get_if<geo::Text>(&entity.geometry); text != nullptr
                && (!text->runs.empty() || text->columnWidth > 0.0 || !geo::isClose(text->spacingFactor, 1.0))) {
                needed = std::max(needed, 24U);
            }
            if (const auto* text = std::get_if<geo::Text>(&entity.geometry); text != nullptr
                && (!text->paragraphs.empty() || std::ranges::any_of(text->runs, [](const geo::TextRun& run) {
                       return run.format.script == geo::TextScript::Stack;
                   }))) {
                needed = std::max(needed, 25U);
            }
            if (const auto* view = std::get_if<model::SheetView>(&entity.geometry); view != nullptr && !view->frozenLayers.empty()) {
                needed = std::max(needed, 20U);
            }
            if (const auto* view = std::get_if<model::SheetView>(&entity.geometry); view != nullptr && !view->looks.empty()) {
                needed = std::max(needed, 34U);
            }
            if (const auto* insert = std::get_if<model::Insert>(&entity.geometry); insert != nullptr && insert->clip.isSet()) {
                needed = std::max(needed, 31U);
            }
            if (model::isAnnotative(entity.geometry)) {
                needed = std::max(needed, 35U);
            }
            if (const auto* image = std::get_if<model::RasterImage>(&entity.geometry)) {
                needed = std::max(needed, image->page > 0 ? 65U : 33U);
            }
            if (std::holds_alternative<geo::ConstructionLine>(entity.geometry)) {
                needed = std::max(needed, 17U);
            } else if (std::holds_alternative<geo::Region>(entity.geometry)) {
                needed = std::max(needed, 16U);
            } else if (const auto* hatch = std::get_if<geo::Hatch>(&entity.geometry); hatch != nullptr && (hatch->gradient || hatch->cover)) {
                needed = std::max(needed, hatch->cover ? 55U : 15U);
            }
        }
    };
    look(document.entities());
    for (const auto& block : document.blocks()) {
        look(block->entities);
        if (model::isReference(*block)) {
            needed = std::max(needed, 30U);
        } else if (block->traits != model::BlockTraits{}) {
            const auto sign = block->traits.sign;
            needed = std::max(needed, sign > model::SignKind::Slope ? 29U : sign == model::SignKind::Slope ? 28U : sign != model::SignKind::Symbol ? 27U : 26U);
        }
    }
    for (const auto& block : document.blocks()) {
        const auto& behavior = block->traits.behavior;
        if (behavior.empty()) {
            continue;
        }
        const bool stretchesOnly = behavior.choices.empty() && std::ranges::all_of(behavior.parameters, [](const auto& p) {
            return p.kind == model::BlockParameterKind::Length
                && std::ranges::all_of(p.actions, [](const auto& a) { return a.kind == model::BlockActionKind::Stretch; });
        });
        const auto off = [](const auto& what) { return what.offIn != 0; };
        const bool someOff = std::ranges::any_of(behavior.choices, off) || std::ranges::any_of(behavior.parameters, [&](const auto& p) {
            return off(p) || std::ranges::any_of(p.actions, off);
        });
        const bool newer = std::ranges::any_of(behavior.parameters, [](const auto& p) {
            return std::ranges::any_of(p.actions, [](const auto& a) { return a.kind == model::BlockActionKind::Scale || a.angle != 0.0 || !a.spared.empty(); });
        });
        const bool joined = std::ranges::any_of(behavior.parameters, &model::BlockParameter::joined);
        const bool wider = std::ranges::any_of(behavior.choices, [&](const auto& choice) {
            return !choice.texts.empty() || choice.setsLook() || std::ranges::any_of(choice.parameters, [&](const auto& name) {
                const auto it = std::ranges::find(behavior.parameters, name, &model::BlockParameter::name);
                return it != behavior.parameters.end() && it->kind != model::BlockParameterKind::Length;
            });
        });
        needed = std::max(needed, behavior.hasFormulas() || !behavior.variables.empty() ? 44U : behavior.ties() ? 43U : wider ? 42U : joined ? 41U : newer || behavior.alignment ? 40U : someOff ? 39U : !behavior.looks.empty() ? 38U : stretchesOnly ? 36U : 37U);
    }
    if (std::ranges::any_of(document.linetypes(), [](const model::Linetype& l) { return !l.pattern.marks.empty(); })) {
        needed = std::max(needed, 27U);
    }
    if (!document.layerStates().empty()) {
        needed = std::max(needed, 21U);
    }
    if (!document.notes().empty()) {
        needed = std::max(needed, 68U);
    }
    if (!document.mapContents().empty()) {
        needed = std::max(needed, 67U);
    }
    if (document.coordinateSystem().isSet()) {
        needed = std::max(needed, 66U);
    }
    if (!document.dataSets().empty()) {
        needed = std::max(needed, 63U);
    }
    const auto notPrinted = [](const auto& holder) { return !std::ranges::all_of(holder, &model::Layer::printed); };
    if (notPrinted(document.layers())
        || std::ranges::any_of(document.layerStates(), notPrinted, &model::LayerState::layers)) {
        needed = std::max(needed, 22U);
    }
    if (document.units() != model::DrawingUnits{}) {
        needed = std::max(needed, 18U);
    }
    if (document.project() != model::ProjectSettings{}) {
        needed = std::max(needed, 32U);
    }
    if (!document.ucsState().current.isWorld() || !document.ucsState().named.empty()) {
        needed = std::max(needed, 45U);
    }
    if (document.viewRotation().radians() != 0.0) {
        needed = std::max(needed, 47U);
    }
    if (std::ranges::any_of(document.namedViews(), [&](const auto& view) { return hasPlace(document, view); })) {
        needed = std::max(needed, 52U);
    }
    if (!document.screenParts().empty() || !document.namedScreenParts().empty()) {
        needed = std::max(needed, 61U);
    }
    const model::LeaderStyles usual;
    if (hasOwnLeaderStyles(document) && document.leaderStyles() != usual) {
        needed = std::max(needed, 54U);
    }
    if (document.multilineStyles() != model::MultilineStyles{}) {
        needed = std::max(needed, 59U);
    }
    if (document.imageSettings() != model::ImageSettings{}) {
        needed = std::max(needed, 58U);
    }
    if (document.pointStyle() != model::PointStyle{} || !std::ranges::equal(document.scales(), model::standardScales())) {
        needed = std::max(needed, 54U);
    }
    if (document.blockBehavior() == nullptr && !document.ties().constraints.empty()) {
        needed = std::max(needed, 49U);
    }
    if (document.blockBehavior() == nullptr && hasParameters(document.ties())) {
        needed = std::max(needed, 50U);
    }
    const auto annotative = [](const auto& holder) { return holder.annotative; };
    if (document.annotation() != model::AnnotationSettings{} || std::ranges::any_of(document.textStyles().styles, annotative)
        || std::ranges::any_of(document.dimensionStyles().styles, annotative)
        || std::ranges::any_of(document.leaderStyles().styles, annotative)
        || std::ranges::any_of(document.blocks(), [](const auto& b) { return b->traits.annotative; })) {
        needed = std::max(needed, 35U);
    }
    return needed;
}

QJsonObject drawingObject(const model::Document& document, const std::filesystem::path& folder, bool whole = false) {
    QJsonArray layers;
    for (const auto& layer : document.layers()) {
        layers.append(layerObject(document, layer));
    }
    QJsonArray entities;
    for (const auto& entity : document.entities()) {
        entities.append(entityObject(document, entity, folder));
    }

    QJsonArray layouts;
    for (const auto& layout : document.layouts()) {
        layouts.append(QJsonObject{
            {"id", idValue(layout.id.value)},
            {"name", qstr(layout.name)},
            {"width", layout.width},
            {"height", layout.height},
            {"margin", layout.margin},
            {"monochrome", layout.monochrome},
        });
    }
    QJsonArray blocks;
    for (const auto& block : document.blocks()) {
        blocks.append(blockObject(document, *block, folder));
    }
    QJsonArray linetypes;
    for (const auto& linetype : document.linetypes()) {
        linetypes.append(linetypeObject(linetype));
    }
    QJsonArray textStyles;
    for (const auto& style : document.textStyles().styles) {
        textStyles.append(textStyleObject(style));
    }
    QJsonArray dimensionStyles;
    for (const auto& style : document.dimensionStyles().styles) {
        dimensionStyles.append(dimensionStyleObject(style));
    }
    QJsonArray tableStyles;
    for (const auto& style : document.tableStyles().styles) {
        tableStyles.append(tableStyleObject(style));
    }
    const auto& settings = document.lineSettings();
    QJsonObject active{{"color", color(document.activeColor())}};
    insertLineStyle(active, document, settings.linetype, settings.lineweight);

    QJsonObject root{
        {"format", qstr(kFormatName)},
        {"schema_version", static_cast<int>(neededVersion(document))},
        {"name", qstr(document.name())},
        {"active_layer", idValue(document.activeLayerId().value)},
        {"active", active},
        {"linetype_scale", settings.linetypeScale},
        {"linetypes", linetypes},
        {"text_styles", textStyles},
        {"active_text_style", qstr(document.currentTextStyle().name)},
        {"dimension_styles", dimensionStyles},
        {"active_dimension_style", qstr(document.currentDimensionStyle().name)},
        {"table_styles", tableStyles},
        {"active_table_style", qstr(document.currentTableStyle().name)},
        {"layers", layers},
        {"blocks", blocks},
        {"layouts", layouts},
        {"entities", entities},
    };
    if (whole || neededVersion(document) >= 54 || hasOwnLeaderStyles(document)) {
        QJsonArray styles;
        for (const auto& style : document.leaderStyles().styles) {
            styles.append(leaderStyleObject(style));
        }
        root.insert("leader_styles", styles);
        root.insert("active_leader_style", qstr(document.currentLeaderStyle().name));
    }
    if (whole || neededVersion(document) >= 59) {
        QJsonArray styles;
        for (const auto& style : document.multilineStyles().styles) {
            styles.append(multilineStyleObject(document, style));
        }
        root.insert("multiline_styles", styles);
        root.insert("active_multiline_style", qstr(document.currentMultilineStyle().name));
    }
    if (const auto& images = document.imageSettings(); images != model::ImageSettings{}) {
        root.insert("images", QJsonObject{
            {"frames", static_cast<int>(images.imageFrames)}, {"clip_frames", static_cast<int>(images.clipFrames)}, {"draft", images.draft}
        });
    }
    if (const auto& points = document.pointStyle(); points != model::PointStyle{}) {
        root.insert("points", QJsonObject{{"mode", points.mode}, {"size", points.size}});
    }
    if (!std::ranges::equal(document.scales(), model::standardScales())) {
        QJsonArray scales;
        std::ranges::for_each(document.scales(), [&](double scale) { scales.append(scale); });
        root.insert("scales", scales);
    }
    if (!document.layerStates().empty()) {
        QJsonArray states;
        for (const auto& state : document.layerStates()) {
            QJsonArray saved;
            for (const auto& layer : state.layers) {
                saved.append(layerObject(document, layer));
            }
            states.append(QJsonObject{
                {"name", qstr(state.name)},
                {"description", qstr(state.description)},
                {"active_layer", idValue(state.active.value)},
                {"layers", saved},
            });
        }
        root.insert("layer_states", states);
    }
    if (const auto& map = document.mapContents(); !map.empty()) {
        root.insert("map", mapObject(map, folder));
    }
    if (!document.notes().empty()) {
        root.insert("notes", notesArray(document.notes(), folder));
    }
    if (const auto& system = document.coordinateSystem(); system.isSet()) {
        root.insert("coordinate_system", QJsonObject{{"code", qstr(system.code)}, {"name", qstr(system.name)}});
    }
    if (!document.dataSets().empty()) {
        QJsonArray sets;
        for (const auto& set : document.dataSets()) {
            QJsonArray fields;
            for (const auto& field : set.fields) {
                const auto kind = model::kDataKindNames[static_cast<std::size_t>(field.kind)];
                QJsonObject described{{"name", qstr(field.name)}, {"kind", QString::fromLatin1(kind.data(), static_cast<qsizetype>(kind.size()))}};
                if (!field.options.empty()) {
                    QJsonArray options;
                    std::ranges::for_each(field.options, [&](const auto& option) { options.append(qstr(option)); });
                    described.insert("options", options);
                }
                fields.append(described);
            }
            sets.append(QJsonObject{{"name", qstr(set.name)}, {"fields", fields}});
        }
        root.insert("data_sets", sets);
    }
    if (const auto& units = document.units(); units != model::DrawingUnits{}) {
        root.insert("units", QJsonObject{
            {"length", static_cast<int>(units.length)},
            {"length_precision", units.lengthPrecision},
            {"angle", static_cast<int>(units.angle)},
            {"angle_precision", units.anglePrecision},
            {"clockwise", units.clockwise},
            {"zero_direction", units.zeroDirection},
            {"insert", units.insertUnit},
        });
    }
    if (const auto& annotation = document.annotation(); annotation != model::AnnotationSettings{}) {
        root.insert("annotation", QJsonObject{
            {"scale", annotation.scale}, {"all_visible", annotation.allVisible}, {"add_scales", annotation.addScales},
        });
    }
    if (const auto& project = document.project(); project != model::ProjectSettings{}) {
        QJsonObject object{
            {"title", QString::fromStdString(project.title)},
            {"author", QString::fromStdString(project.author)},
            {"notes", QString::fromStdString(project.notes)},
        };
        for (const auto& [key, rgb] : {std::pair{"background", project.background}, std::pair{"grid", project.grid}}) {
            if (rgb) {
                object.insert(QString::fromLatin1(key), color(model::ColorRgb{rgb->r, rgb->g, rgb->b}));
            }
        }
        root.insert("project", object);
    }
    if (const double level = document.viewRotation().radians(); level != 0.0) {
        root.insert("view_rotation", level);
    }
    if (document.blockBehavior() == nullptr && !document.ties().constraints.empty()) {
        root.insert("constraints", constraintsArray(document.ties().constraints));
    }
    if (document.blockBehavior() == nullptr && hasParameters(document.ties())) {
        const auto& ties = document.ties();
        root.insert("parameters", QJsonObject{{"lengths", parametersArray(ties.parameters)}, {"variables", variablesArray(ties.variables)}});
    }
    if (const auto& ucs = document.ucsState().current; !ucs.isWorld()) {
        root.insert("ucs", ucsObject(ucs));
    }
    if (const auto& named = document.ucsState().named; !named.empty()) {
        QJsonArray array;
        for (const auto& saved : named) {
            auto object = ucsObject(saved.ucs);
            object.insert("name", QString::fromStdString(saved.name));
            array.append(object);
        }
        root.insert("named_ucs", array);
    }
    QJsonArray views;
    for (const auto& view : document.namedViews()) {
        if (hasPlace(document, view)) {
            views.append(viewObject(view));
        }
    }
    if (!views.empty()) {
        root.insert("named_views", views);
    }
    if (!document.screenParts().empty()) {
        root.insert("screen_parts", screenPartsArray(document.screenParts()));
    }
    QJsonArray named;
    for (const auto& saved : document.namedScreenParts()) {
        named.append(QJsonObject{{"name", QString::fromStdString(saved.name)}, {"parts", screenPartsArray(saved.parts)}});
    }
    if (!named.empty()) {
        root.insert("named_screen_parts", named);
    }
    QJsonArray groups;
    for (const auto& [group, members] : model::groupsOf(document)) {
        QJsonArray objects;
        std::ranges::for_each(members, [&](auto member) { objects.append(idValue(member.value)); });
        groups.append(QJsonObject{{"name", qstr(group->name)}, {"description", qstr(group->description)}, {"objects", objects}});
    }
    if (!groups.empty()) {
        root.insert("groups", groups);
    }
    return root;
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

/// Before a compressed drawing; older files are plain JSON. The line ends show
/// when something has sent the file as text, as in PNG.
constexpr std::string_view kCompressed{"PONG\r\n\x1a\n"};
constexpr std::string_view kOldCompressed{"MCAD\r\n\x1a\n"};
static_assert(kOldCompressed.size() == kCompressed.size());
constexpr qsizetype kLengthBytes = 4; ///< qCompress writes the length first
constexpr quint64 kMostTimes = 1032;  ///< zlib cannot make anything smaller than this

QByteArray packed(const QByteArray& json) {
    return QByteArray{kCompressed.data(), static_cast<qsizetype>(kCompressed.size())} + qCompress(json);
}

/// Empty when it is damaged; zlib keeps a checksum.
QByteArray unpacked(const QByteArray& content) {
    const auto body = content.sliced(static_cast<qsizetype>(kCompressed.size()));
    if (body.size() <= kLengthBytes) {
        return {};
    }
    const auto length = qFromBigEndian<quint32>(body.constData());
    if (length > static_cast<quint64>(body.size()) * kMostTimes) {
        return {}; // or a damaged length would take gigabytes of memory
    }
    return qUncompress(body);
}

} // namespace

QJsonObject wholeDrawing(const model::Document& document, const std::filesystem::path& folder) {
    auto out = drawingObject(document, folder, true);
    out.insert(QLatin1String{"schema_version"}, static_cast<int>(kCurrentSchemaVersion));
    return out;
}

std::expected<model::Document, NativeError> drawingFrom(const QJsonObject& root, const std::filesystem::path& folder) {
    return readDocument(root, folder);
}

std::string serialize(const model::Document& document, const std::filesystem::path& folder) {
    return QJsonDocument{drawingObject(document, folder)}.toJson(QJsonDocument::Indented).toStdString();
}

std::expected<model::Document, NativeError> deserialize(std::string_view json, const std::filesystem::path& folder) {
    QJsonParseError parseError{};
    const auto parsed = QJsonDocument::fromJson(
        QByteArray{json.data(), static_cast<qsizetype>(json.size())},
        &parseError
    );
    if (parseError.error != QJsonParseError::NoError) {
        return fail(QStringLiteral("Invalid JSON (byte %1): %2")
                        .arg(parseError.offset)
                        .arg(parseError.errorString()));
    }
    if (!parsed.isObject()) {
        return fail(said("This is not a PongoCAD drawing"));
    }
    return readDocument(parsed.object(), folder);
}

std::expected<void, NativeError> saveFile(
    const model::Document& document, const std::filesystem::path& filePath, const std::filesystem::path& folder
) {
    QSaveFile file{QString::fromStdU16String(filePath.u16string())};
    if (!file.open(QIODevice::WriteOnly)) {
        return fail(said("The file cannot be saved: %1").arg(file.errorString()));
    }
    const QJsonDocument json{drawingObject(document, folder.empty() ? std::filesystem::absolute(filePath).parent_path() : folder)};
    const auto content = packed(json.toJson(QJsonDocument::Compact));
    if (file.write(content) != content.size()) {
        file.cancelWriting();
        return fail(said("Error while saving the file: %1").arg(file.errorString()));
    }
    if (!file.commit()) {
        return fail(said("The file cannot be saved: %1").arg(file.errorString()));
    }
    return {};
}

std::expected<model::Document, NativeError> loadFile(const std::filesystem::path& filePath, const std::filesystem::path& folder) {
    QFile file{QString::fromStdU16String(filePath.u16string())};
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(said("The file cannot be opened: %1").arg(file.errorString()));
    }
    QByteArray content = file.readAll();
    if (content.startsWith(kCompressed) || content.startsWith(kOldCompressed)) {
        content = unpacked(content);
        if (content.isEmpty()) {
            return fail(said("The file is damaged and cannot be read"));
        }
    }
    return deserialize(
        std::string_view{content.constData(), static_cast<std::size_t>(content.size())},
        folder.empty() ? std::filesystem::absolute(filePath).parent_path() : folder
    );
}

} // namespace pongocad::io::native
