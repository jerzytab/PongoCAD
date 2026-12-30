#include <pongocad/automation/ScriptDocument.hpp>
#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/LineText.hpp>

#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Fields.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/DrawOrder.hpp>
#include <pongocad/core/model/HatchBoundary.hpp>
#include <pongocad/core/model/Measure.hpp>

#include "Said.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <iterator>
#include <optional>
#include <utility>
#include <variant>

namespace pongocad::automation {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using core::commands::AddEntitiesCommand;

/// Thrown while a request is read, so that the readers stay short; call()
/// turns it into the answer.
struct BadRequest {
    QString message;
};

[[noreturn]] void refuse(QString message) {
    throw BadRequest{std::move(message)};
}

QString text(std::string_view value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

double number(const QJsonValue& value, const QString& name) {
    const double read = value.toDouble(std::nan(""));
    if (!std::isfinite(read)) {
        refuse(said("“%1” has to be a number").arg(name));
    }
    return read;
}

double positive(const QJsonValue& value, const QString& name) {
    const double read = number(value, name);
    if (read <= geo::kDefaultEps) {
        refuse(said("“%1” has to be greater than zero").arg(name));
    }
    return read;
}

geo::Vec2 point(const QJsonValue& value, const QString& name) {
    const auto pair = value.toArray();
    if (pair.size() != 2) {
        refuse(said("“%1” has to be a point (x, y)").arg(name));
    }
    return {number(pair[0], name), number(pair[1], name)};
}

geo::Angle angle(const QJsonValue& value, const QString& name) {
    return geo::Angle::fromDegrees(number(value, name));
}

QJsonArray json(const geo::Vec2& p) {
    return {p.x, p.y};
}

QString hex(const model::ColorRgb& c) {
    return QStringLiteral("#%1%2%3").arg(c.r, 2, 16, QLatin1Char('0')).arg(c.g, 2, 16, QLatin1Char('0')).arg(c.b, 2, 16, QLatin1Char('0'));
}

/// What an insert of a dynamic block has of its own, by names.
QJsonObject parametersOf(const model::BlockDefinition& block) {
    QJsonObject out;
    const auto& behavior = block.traits.behavior;
    for (std::size_t i = 0; i < behavior.parameters.size(); ++i) {
        const auto value = model::parameterValue(block, i);
        const auto key = QString::fromStdString(behavior.parameters[i].name);
        switch (behavior.parameters[i].kind) {
            case model::BlockParameterKind::Length: out.insert(key, value.x); break;
            case model::BlockParameterKind::Turn: out.insert(key, geo::Angle::fromRadians(value.x).degrees()); break;
            case model::BlockParameterKind::Flip: out.insert(key, value.x != 0.0); break;
            case model::BlockParameterKind::Place: out.insert(key, json(geo::Vec2{value.x, value.y})); break;
        }
    }
    for (const auto& choice : behavior.choices) {
        const auto row = model::chosenRow(block, choice);
        out.insert(QString::fromStdString(choice.name), row ? QJsonValue{QString::fromStdString(choice.rows[*row].name)} : QJsonValue{QJsonValue::Null});
        for (std::size_t i = 0; i < choice.texts.size(); ++i) {
            out.insert(QString::fromStdString(choice.texts[i]), row ? QJsonValue{QString::fromStdString(choice.rows[*row].texts[i])} : QJsonValue{QJsonValue::Null});
        }
    }
    if (const auto& looks = behavior.looks; !looks.empty()) {
        out.insert(QString::fromStdString(looks.name), QString::fromStdString(looks.all[block.look].name));
    }
    return out;
}

/// "#rrggbb"; null is "ByLayer".
model::ColorRgb color(const QJsonValue& value) {
    if (value.isNull()) {
        return model::ColorRgb::fromByLayer();
    }
    const QString read = value.toString();
    bool ok = false;
    const uint rgb = read.size() == 7 && read.startsWith(QLatin1Char('#')) ? read.mid(1).toUInt(&ok, 16) : 0;
    if (!ok) {
        refuse(said("Unknown color: %1").arg(read));
    }
    return {static_cast<std::uint8_t>(rgb >> 16U), static_cast<std::uint8_t>((rgb >> 8U) & 0xffU), static_cast<std::uint8_t>(rgb & 0xffU)};
}

/// The name of a linetype, null being "ByLayer".
QJsonValue linetypeName(const model::Document& document, model::LinetypeId id) {
    const auto* linetype = document.findLinetype(id);
    return linetype != nullptr ? QJsonValue{text(linetype->name)} : QJsonValue{};
}

model::LinetypeId linetypeNamed(const model::Document& document, const QJsonValue& name) {
    if (name.isNull()) {
        return model::LinetypeId::byLayer();
    }
    const auto* linetype = document.findLinetypeByName(name.toString().toStdString());
    if (linetype == nullptr) {
        refuse(said("There is no linetype “%1”").arg(name.toString()));
    }
    return linetype->id;
}

constexpr qsizetype kMostOfMarks = 1000; // of strokes and points too; as in the file

/// What a linetype draws besides its dashes: a text or strokes.
geo::LineMark lineMark(const QJsonObject& object) {
    constexpr qsizetype kLongestText = 200;
    geo::LineMark mark{
        .at = number(object.value(QStringLiteral("at")), QStringLiteral("at")),
        .offset = number(object.value(QStringLiteral("offset")), QStringLiteral("offset")),
    };
    const QString words = object.value(QStringLiteral("text")).toString();
    const auto strokes = object.value(QStringLiteral("strokes")).toArray();
    if (words.isEmpty() == strokes.isEmpty() || words.size() > kLongestText || strokes.size() > kMostOfMarks) {
        refuse(said("A mark in a line needs a text or strokes"));
    }
    if (!words.isEmpty()) {
        mark.text = words.toStdString();
        mark.height = positive(object.value(QStringLiteral("height")), QStringLiteral("height"));
        return mark;
    }
    mark.filled = object.value(QStringLiteral("filled")).toBool();
    for (const auto& stroke : strokes) {
        const auto points = stroke.toArray();
        if (points.size() < 2 || points.size() > kMostOfMarks) {
            refuse(said("A stroke of a mark needs at least two points"));
        }
        auto& line = mark.strokes.emplace_back();
        for (const auto& p : points) {
            line.push_back(point(p, QStringLiteral("strokes")));
        }
    }
    return mark;
}

/// A pattern by its name, or one described in the script.
geo::HatchPattern hatchPattern(const QJsonValue& value) {
    if (!value.isObject()) {
        const auto* known = geo::findHatchPattern(value.toString().toStdString());
        if (known == nullptr) {
            refuse(said("There is no hatch pattern “%1”").arg(value.toString()));
        }
        return *known;
    }
    geo::HatchPattern made;
    made.name = value[QStringLiteral("name")].toString().trimmed().toStdString();
    made.description = value[QStringLiteral("description")].toString().toStdString();
    if (made.name.empty() || geo::isStandardHatchPattern(made.name)) {
        refuse(said("A hatch pattern of your own needs a name of its own"));
    }
    for (const auto& item : value[QStringLiteral("lines")].toArray()) {
        geo::HatchLine line;
        line.angle = angle(item[QStringLiteral("angle")], QStringLiteral("angle"));
        line.base = point(item[QStringLiteral("base")], QStringLiteral("base"));
        line.offset = point(item[QStringLiteral("offset")], QStringLiteral("offset"));
        for (const auto& dash : item[QStringLiteral("dashes")].toArray()) {
            line.dashes.push_back(number(dash, QStringLiteral("dashes")));
        }
        if (geo::isZero(line.offset.y)) {
            refuse(said("The lines of the hatch pattern lie on top of one another"));
        }
        made.lines.push_back(std::move(line));
    }
    if (made.lines.empty()) {
        refuse(said("The hatch pattern has no lines"));
    }
    return made;
}

constexpr std::array kSigns{
    std::pair{model::SignKind::Symbol, "symbol"}, std::pair{model::SignKind::Line, "line"},
    std::pair{model::SignKind::Area, "area"}, std::pair{model::SignKind::AreaAlong, "area_along"},
    std::pair{model::SignKind::Slope, "slope"}, std::pair{model::SignKind::Opening, "opening"},
    std::pair{model::SignKind::AreaCorners, "area_corners"},
};

struct TypeName {
    QString operator()(const geo::LineSegment&) const { return QStringLiteral("line"); }
    QString operator()(const geo::Circle&) const { return QStringLiteral("circle"); }
    QString operator()(const geo::Arc&) const { return QStringLiteral("arc"); }
    QString operator()(const geo::Polyline&) const { return QStringLiteral("polyline"); }
    QString operator()(const geo::Point&) const { return QStringLiteral("point"); }
    QString operator()(const geo::Ellipse&) const { return QStringLiteral("ellipse"); }
    QString operator()(const geo::Text&) const { return QStringLiteral("text"); }
    QString operator()(const geo::Dimension&) const { return QStringLiteral("dimension"); }
    QString operator()(const geo::Leader&) const { return QStringLiteral("leader"); }
    QString operator()(const model::Multiline&) const { return QStringLiteral("multiline"); }
    QString operator()(const geo::Table&) const { return QStringLiteral("table"); }
    QString operator()(const geo::Hatch& hatch) const { return hatch.cover ? QStringLiteral("wipeout") : QStringLiteral("hatch"); }
    QString operator()(const geo::Spline&) const { return QStringLiteral("spline"); }
    QString operator()(const geo::Region&) const { return QStringLiteral("region"); }
    QString operator()(const geo::ConstructionLine&) const { return QStringLiteral("construction_line"); }
    QString operator()(const model::Insert&) const { return QStringLiteral("insert"); }
    QString operator()(const model::RasterImage&) const { return QStringLiteral("image"); }
    QString operator()(const model::SheetView&) const { return QStringLiteral("sheet_view"); }
};

constexpr std::array kDimensionKinds{
    std::pair{geo::DimensionKind::Linear, "linear"},     std::pair{geo::DimensionKind::Aligned, "aligned"},
    std::pair{geo::DimensionKind::Radius, "radius"},     std::pair{geo::DimensionKind::Diameter, "diameter"},
    std::pair{geo::DimensionKind::Angular, "angular"},   std::pair{geo::DimensionKind::ArcLength, "arc_length"},
    std::pair{geo::DimensionKind::Ordinate, "ordinate"}, std::pair{geo::DimensionKind::JoggedRadius, "jogged_radius"},
};

/// Read only: another block or kind is another object.
bool isFixed(const QString& field) {
    return field == QStringLiteral("kind") || field == QStringLiteral("value") || field == QStringLiteral("block");
}

/// What a script can read, and for most kinds also set.
QJsonObject fields(const model::EntityGeometry& geometry) {
    const auto name = [](const char* key) { return QString::fromLatin1(key); };
    QJsonObject out;
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        out = {{name("start"), json(line->start)}, {name("end"), json(line->end)}};
    } else if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        out = {{name("center"), json(circle->center)}, {name("radius"), circle->radius}};
    } else if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        out = {{name("center"), json(arc->center)},
               {name("radius"), arc->radius},
               {name("start_angle"), arc->startAngle.degrees()},
               {name("end_angle"), arc->endAngle.degrees()}};
    } else if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        QJsonArray points;
        QJsonArray bulges;
        for (const auto& vertex : polyline->vertices) {
            points.append(json(vertex.position));
            bulges.append(vertex.bulge);
        }
        out = {{name("points"), points}, {name("bulges"), bulges}, {name("closed"), polyline->closed}};
    } else if (const auto* multiline = std::get_if<model::Multiline>(&geometry)) {
        QJsonArray points;
        for (const auto& point : multiline->points) {
            points.append(json(point));
        }
        out = {{name("points"), points},
               {name("closed"), multiline->closed},
               {name("scale"), multiline->scale},
               {name("style"), text(multiline->style.name)}};
    } else if (const auto* at = std::get_if<geo::Point>(&geometry)) {
        out = {{name("position"), json(at->position)}};
    } else if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        out = {{name("center"), json(ellipse->center)},
               {name("major_axis"), json(ellipse->majorAxis)},
               {name("ratio"), ellipse->ratio}};
    } else if (const auto* words = std::get_if<geo::Text>(&geometry)) {
        out = {{name("text"), text(words->content)},
               {name("position"), json(words->position)},
               {name("height"), words->height},
               {name("rotation"), words->rotation.degrees()}};
    } else if (const auto* dimension = std::get_if<geo::Dimension>(&geometry)) {
        const auto kind = std::ranges::find(kDimensionKinds, dimension->kind, [](const auto& pair) { return pair.first; });
        out = {{name("kind"), name(kind->second)},
               {name("first"), json(dimension->first)},
               {name("second"), json(dimension->second)},
               {name("line_point"), json(dimension->linePoint)},
               {name("text"), text(dimension->text)},
               {name("value"), dimension->value()}};
        if (dimension->kind == geo::DimensionKind::Linear || dimension->kind == geo::DimensionKind::Ordinate) {
            out.insert(name("rotation"), dimension->rotation.degrees());
        }
        if (dimension->kind >= geo::DimensionKind::Angular) {
            out.insert(name("vertex"), json(dimension->vertex));
        }
    } else if (const auto* insert = std::get_if<model::Insert>(&geometry); insert != nullptr && insert->block) {
        QJsonObject attributes;
        for (const auto* definition : model::attributesOf(*insert->block)) {
            attributes.insert(text(definition->content), text(model::attributeValue(*insert, *definition)));
        }
        out = {{name("block"), text(insert->blockName())},
               {name("position"), json(insert->position)},
               {name("scale_x"), insert->scaleX},
               {name("scale_y"), insert->scaleY},
               {name("rotation"), insert->rotation.degrees()},
               {name("attributes"), attributes}};
        if (!insert->block->traits.behavior.empty()) {
            out.insert(name("parameters"), parametersOf(*insert->block));
        }
    } else if (const auto* table = std::get_if<geo::Table>(&geometry)) {
        QJsonArray rows;
        for (std::size_t r = 0; r < table->rows.size(); ++r) {
            QJsonArray row;
            for (std::size_t c = 0; c < table->columns.size(); ++c) {
                row.append(text(table->cell(r, c)));
            }
            rows.append(row);
        }
        out = {{name("position"), json(table->position)},
               {name("rotation"), table->rotation.degrees()},
               {name("text_scale"), table->scale},
               {name("cells"), rows}};
    } else if (const auto* hatch = std::get_if<geo::Hatch>(&geometry); hatch != nullptr && !hatch->cover) {
        out = {{name("pattern"), text(hatch->pattern.name)},
               {name("pattern_scale"), hatch->scale},
               {name("rotation"), hatch->rotation.degrees()}};
    } else if (const auto* image = std::get_if<model::RasterImage>(&geometry)) {
        out = {{name("file"), text(image->file)},
               {name("page"), image->page},
               {name("position"), json(image->position)},
               {name("width"), image->width()},
               {name("height"), image->height()},
               {name("rotation"), image->rotation().degrees()},
               {name("fade"), image->fade}};
    } else if (const auto* view = std::get_if<model::SheetView>(&geometry)) {
        out = {{name("center"), json(view->center)},
               {name("width"), view->width},
               {name("height"), view->height},
               {name("view_center"), json(view->viewCenter)},
               {name("view_scale"), view->scale}};
    }
    return out;
}

/// Paper millimetres per unit: a number or a text like "1:50".
double viewScale(const QJsonValue& value) {
    if (!value.isString()) {
        return positive(value, QStringLiteral("scale"));
    }
    const auto scale = model::parseScale(value.toString().toStdString());
    if (!scale) {
        refuse(said("Unknown scale: %1").arg(value.toString()));
    }
    return *scale;
}

/// The size, the margin and the colours of a sheet.
void setSheet(model::Layout& layout, const QJsonObject& set) {
    if (const auto paper = set.value(QStringLiteral("paper")); paper.isString()) {
        const auto sizes = model::paperSizes();
        const auto at = std::ranges::find_if(sizes, [&](const auto& size) {
            return text(std::string{size.name}).compare(paper.toString(), Qt::CaseInsensitive) == 0;
        });
        if (at == sizes.end()) {
            refuse(said("Unknown paper “%1”: give A4, A3, A2, A1, A0 or a size in millimeters").arg(paper.toString()));
        }
        const bool landscape = set.value(QStringLiteral("landscape")).toBool(true);
        layout.width = landscape ? at->height : at->width;
        layout.height = landscape ? at->width : at->height;
    }
    const auto with = [&](const char* key, double& to) {
        if (const auto value = set.value(QString::fromLatin1(key)); !value.isUndefined() && !value.isNull()) {
            to = number(value, QString::fromLatin1(key));
        }
    };
    with("width", layout.width);
    with("height", layout.height);
    with("margin", layout.margin);
    if (const auto black = set.value(QStringLiteral("monochrome")); black.isBool()) {
        layout.monochrome = black.toBool();
    }
    constexpr double kSmallest = 10.0; // as in PAGESETUP
    constexpr double kLargest = 5000.0;
    if (std::min(layout.width, layout.height) < kSmallest || std::max(layout.width, layout.height) > kLargest) {
        refuse(said("The side of a sheet has to be from 10 to 5000 mm"));
    }
    if (layout.margin < 0.0 || 2.0 * layout.margin >= std::min(layout.width, layout.height)) {
        refuse(said("The margin does not suit the sheet"));
    }
}

void setLayoutName(model::Layout& layout, const QString& given, const model::Document& document) {
    const QString name = given.trimmed();
    static const QString kForbidden = QStringLiteral("<>/\\\":;?*|,=`");
    if (name.isEmpty() || std::ranges::any_of(name, [](QChar c) { return kForbidden.contains(c); })) {
        refuse(said("“%1” cannot be the name of a layout").arg(name));
    }
    const auto same = [&](const model::Layout& other) {
        return other.id != layout.id && text(other.name).compare(name, Qt::CaseInsensitive) == 0;
    };
    if (name.compare(QStringLiteral("Model"), Qt::CaseInsensitive) == 0 || std::ranges::any_of(document.layouts(), same)) {
        refuse(said("Layout “%1” already exists").arg(name));
    }
    layout.name = name.toStdString();
}

/// Texts as they are, numbers with the decimal separator of the table.
std::string cellText(const QJsonValue& value, char separator) {
    if (value.isDouble()) {
        QString written = QString::number(value.toDouble(), 'g', 10);
        return written.replace(QLatin1Char('.'), QLatin1Char(separator)).toStdString();
    }
    return value.toString().toStdString();
}

/// Sets those that differ from what the insert has, the lists first.
void setParameters(model::Insert& insert, const QJsonObject& wanted) {
    const auto before = parametersOf(*insert.block);
    const auto held = insert.block; // it is replaced below
    const auto& behavior = held->traits.behavior;
    for (const QString& key : wanted.keys()) {
        if (!before.contains(key)) {
            refuse(said("Block “%1” has no parameter “%2”").arg(text(insert.blockName()), key));
        }
    }
    const auto changes = [&](const std::string& name) {
        const auto key = text(name);
        return wanted.contains(key) && wanted.value(key) != before.value(key);
    };
    if (const auto& looks = behavior.looks; !looks.empty() && changes(looks.name)) {
        const auto name = wanted.value(text(looks.name)).toVariant().toString();
        const auto look = std::ranges::find(looks.all, name.toStdString(), &model::BlockLooks::Look::name);
        if (look == looks.all.end()) {
            refuse(said("Block “%1” has no look “%2”").arg(text(insert.blockName()), name));
        }
        insert.block = model::withLook(insert.block, static_cast<std::size_t>(look - looks.all.begin()));
    }
    for (const auto& choice : behavior.choices) {
        for (const auto& name : choice.texts) {
            if (changes(name)) {
                refuse(said("“%1” only describes the rows of “%2”: change that one").arg(text(name), text(choice.name)));
            }
        }
        if (!changes(choice.name)) {
            continue;
        }
        const auto row = std::ranges::find(choice.rows, wanted.value(text(choice.name)).toString().toStdString(), &model::BlockChoice::Row::name);
        if (row == choice.rows.end()) {
            refuse(said("The list “%1” has no row “%2”").arg(text(choice.name), wanted.value(text(choice.name)).toVariant().toString()));
        }
        insert.block = model::withRow(insert.block, choice, static_cast<std::size_t>(row - choice.rows.begin()));
    }
    auto values = model::parameterValues(*insert.block);
    for (std::size_t i = 0; i < behavior.parameters.size(); ++i) {
        const auto& p = behavior.parameters[i];
        if (!changes(p.name)) {
            continue;
        }
        const auto key = text(p.name);
        if (!p.formula.empty()) {
            refuse(said("“%1” is counted by a formula: change what it depends on").arg(key));
        }
        const auto value = wanted.value(key);
        switch (p.kind) {
            case model::BlockParameterKind::Length:
                values[i].x = number(value, key);
                if (values[i].x <= geo::kDefaultEps) {
                    refuse(said("“%1” has to be greater than zero").arg(key));
                }
                break;
            case model::BlockParameterKind::Turn: values[i].x = geo::Angle::fromDegrees(number(value, key)).radians(); break;
            case model::BlockParameterKind::Flip: values[i].x = value.toBool() ? 1.0 : 0.0; break;
            case model::BlockParameterKind::Place: {
                const auto by = point(value, key);
                values[i] = {by.x, by.y};
                break;
            }
        }
    }
    insert.block = model::withValues(insert.block, std::move(values));
}

void setCells(geo::Table& table, const QJsonValue& rows) {
    const auto given = rows.toArray();
    if (static_cast<std::size_t>(given.size()) != table.rows.size()) {
        refuse(said("The table has %1 rows, but %2 were given").arg(table.rows.size()).arg(given.size()));
    }
    for (std::size_t r = 0; r < table.rows.size(); ++r) {
        const auto row = given[static_cast<qsizetype>(r)].toArray();
        if (static_cast<std::size_t>(row.size()) > table.columns.size()) {
            refuse(said("Row %1 has more cells than the table has columns").arg(r + 1));
        }
        for (std::size_t c = 0; c < table.columns.size(); ++c) {
            table.cell(r, c) = cellText(row.at(static_cast<qsizetype>(c)), table.style.decimalSeparator);
        }
    }
}

/// Widths that keep every text of the table in one line.
void fitColumns(geo::Table& table) {
    const auto shown = table.shownCells();
    const auto widthOf = [&](std::size_t row, std::size_t column, double height) {
        geo::Text words;
        words.style = table.style.textStyle;
        words.height = height * table.scale;
        words.content = shown[row * table.columns.size() + column];
        double widest = 0.0;
        for (const auto line : words.lines()) {
            widest = std::max(widest, words.lineWidth(line));
        }
        constexpr double kSlack = 1.05;
        return widest * kSlack + 2.0 * table.margin();
    };
    const std::size_t firstRow = table.title ? 1 : 0;
    for (std::size_t c = 0; c < table.columns.size(); ++c) {
        double width = 4.0 * table.textHeight();
        for (std::size_t r = firstRow; r < table.rows.size(); ++r) {
            const bool names = table.header && r == firstRow;
            width = std::max(width, widthOf(r, c, names ? table.style.headerHeight : table.style.dataHeight));
        }
        table.columns[c] = width;
    }
    if (table.title) {
        const double wider = widthOf(0, 0, table.style.titleHeight) / table.width();
        for (double& width : table.columns) {
            width *= std::max(wider, 1.0);
        }
    }
}

/// The geometry with the values of `set`; what it does not name stays.
model::EntityGeometry withFields(model::EntityGeometry geometry, const QJsonObject& set) {
    const auto known = fields(geometry);
    for (const QString& key : set.keys()) {
        if (!known.contains(key) || isFixed(key)) {
            refuse(said("Object “%1” has no property “%2” that can be set").arg(std::visit(TypeName{}, geometry), key));
        }
    }
    const auto with = [&](const char* key, auto read, auto& target) {
        const QString name = QString::fromLatin1(key);
        if (set.contains(name)) {
            target = read(set.value(name), name);
        }
    };
    if (auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        with("start", point, line->start);
        with("end", point, line->end);
        if (geo::areClose(line->start, line->end)) {
            refuse(said("The line has no length"));
        }
    } else if (auto* circle = std::get_if<geo::Circle>(&geometry)) {
        with("center", point, circle->center);
        with("radius", positive, circle->radius);
    } else if (auto* arc = std::get_if<geo::Arc>(&geometry)) {
        with("center", point, arc->center);
        with("radius", positive, arc->radius);
        with("start_angle", angle, arc->startAngle);
        with("end_angle", angle, arc->endAngle);
    } else if (auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        const auto points = set.value(QStringLiteral("points"));
        if (!points.isUndefined()) {
            std::vector<geo::PolylineVertex> vertices;
            for (const auto& vertex : points.toArray()) {
                const auto index = vertices.size();
                auto& added = vertices.emplace_back(index < polyline->vertices.size() ? polyline->vertices[index] : geo::PolylineVertex{});
                added.position = point(vertex, QStringLiteral("points"));
            }
            polyline->vertices = std::move(vertices);
        }
        const auto bulges = set.value(QStringLiteral("bulges")).toArray();
        if (static_cast<std::size_t>(bulges.size()) > polyline->vertices.size()) {
            refuse(said("“bulges” has more values than there are points"));
        }
        for (qsizetype i = 0; i < bulges.size(); ++i) {
            polyline->vertices[static_cast<std::size_t>(i)].bulge = number(bulges[i], QStringLiteral("bulges"));
        }
        polyline->closed = set.value(QStringLiteral("closed")).toBool(polyline->closed);
        if (polyline->vertices.size() < 2) {
            refuse(said("A polyline needs at least two points"));
        }
    } else if (auto* at = std::get_if<geo::Point>(&geometry)) {
        with("position", point, at->position);
    } else if (auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        with("center", point, ellipse->center);
        with("major_axis", point, ellipse->majorAxis);
        with("ratio", positive, ellipse->ratio);
        if (geo::isZero(ellipse->majorAxis.length())) {
            refuse(said("The ellipse has an axis of no length"));
        }
        *ellipse = ellipse->normalized();
    } else if (auto* words = std::get_if<geo::Text>(&geometry)) {
        with("position", point, words->position);
        with("height", positive, words->height);
        with("rotation", angle, words->rotation);
        if (set.contains(QStringLiteral("text"))) {
            words->setContent(set.value(QStringLiteral("text")).toString().toStdString());
        }
        if (words->content.empty()) {
            refuse(said("The text is empty"));
        }
    } else if (auto* dimension = std::get_if<geo::Dimension>(&geometry)) {
        with("first", point, dimension->first);
        with("second", point, dimension->second);
        with("vertex", point, dimension->vertex);
        with("line_point", point, dimension->linePoint);
        with("rotation", angle, dimension->rotation);
        if (set.contains(QStringLiteral("text"))) {
            dimension->text = set.value(QStringLiteral("text")).toString().toStdString();
        }
        const bool angular = dimension->isRound();
        const bool onePoint = dimension->kind == geo::DimensionKind::Ordinate;
        if (onePoint ? false
                     : angular ? geo::areClose(dimension->vertex, dimension->first) || geo::areClose(dimension->vertex, dimension->second)
                    : geo::areClose(dimension->first, dimension->second)) {
            refuse(said("A dimension needs two different points"));
        }
    } else if (auto* insert = std::get_if<model::Insert>(&geometry); insert != nullptr && insert->block) {
        with("position", point, insert->position);
        with("scale_x", number, insert->scaleX);
        with("scale_y", number, insert->scaleY);
        with("rotation", angle, insert->rotation);
        if (geo::isZero(insert->scaleX) || geo::isZero(insert->scaleY)) {
            refuse(said("The scale of a block cannot be zero"));
        }
        if (const auto wanted = set.value(QStringLiteral("parameters")).toObject(); !wanted.isEmpty()) {
            setParameters(*insert, wanted);
        }
        const auto values = set.value(QStringLiteral("attributes")).toObject();
        const auto definitions = model::attributesOf(*insert->block);
        for (const QString& tag : values.keys()) {
            const auto has = [&](const auto* its) { return text(its->content).compare(tag, Qt::CaseInsensitive) == 0; };
            const auto at = std::ranges::find_if(definitions, has);
            if (at == definitions.end()) {
                refuse(said("Block “%1” has no attribute “%2”").arg(text(insert->blockName()), tag));
            }
            model::setAttributeValue(*insert, (*at)->content, values.value(tag).toString().toStdString());
        }
    } else if (auto* table = std::get_if<geo::Table>(&geometry)) {
        with("position", point, table->position);
        with("rotation", angle, table->rotation);
        with("text_scale", positive, table->scale);
        if (set.contains(QStringLiteral("cells"))) {
            setCells(*table, set.value(QStringLiteral("cells")));
        }
    } else if (auto* hatch = std::get_if<geo::Hatch>(&geometry); hatch != nullptr && !hatch->cover) {
        if (set.contains(QStringLiteral("pattern"))) {
            hatch->pattern = hatchPattern(set.value(QStringLiteral("pattern")));
            hatch->gradient.reset();
        }
        with("pattern_scale", positive, hatch->scale);
        with("rotation", angle, hatch->rotation);
        constexpr std::size_t kMostLines = 100'000; // as in HATCH
        const auto lines = hatch->patternLines(kMostLines);
        if (!lines) {
            refuse(said("The hatch pattern is too dense for this area: increase the scale"));
        }
        if (lines->empty() && !hatch->pattern.isSolid()) {
            refuse(said("The hatch pattern is too sparse for this area: decrease the scale"));
        }
    } else if (auto* image = std::get_if<model::RasterImage>(&geometry)) {
        with("position", point, image->position);
        double wanted = image->width();
        with("width", positive, wanted); // the proportions stay
        const double factor = wanted / image->width();
        auto turn = image->rotation();
        with("rotation", angle, turn);
        const auto by = turn - image->rotation();
        image->u = image->u.rotated(by) * factor;
        image->v = image->v.rotated(by) * factor;
        double fade = image->fade;
        with("fade", number, fade);
        if (fade < 0.0 || fade > 100.0) {
            refuse(said("The fade has to be from 0 to 100"));
        }
        image->fade = static_cast<int>(std::lround(fade));
    } else if (auto* view = std::get_if<model::SheetView>(&geometry)) {
        with("center", point, view->center);
        double width = view->width;
        double height = view->height;
        with("width", positive, width);
        with("height", positive, height);
        view->resize(width, height);
        with("view_center", point, view->viewCenter);
        if (set.contains(QStringLiteral("view_scale"))) {
            view->scale = viewScale(set.value(QStringLiteral("view_scale")));
        }
    }
    return geometry;
}

std::vector<model::EntityId> idsIn(const QJsonValue& value) {
    std::vector<model::EntityId> ids;
    for (const auto& id : value.toArray()) {
        ids.push_back(model::EntityId{static_cast<std::uint64_t>(id.toInteger())});
    }
    return ids;
}

geo::Dimension newDimension(QJsonObject& object, const model::Document& document) {
    const auto kind = object.take(QStringLiteral("kind")).toString().toStdString();
    const auto known = std::ranges::find(kDimensionKinds, kind, [](const auto& pair) { return pair.second; });
    if (known == kDimensionKinds.end()) {
        refuse(said("Unknown kind of dimension"));
    }
    geo::Dimension made;
    made.kind = known->first;
    made.style = document.currentDimensionStyle();
    made.annotation = model::newAnnotation(document, made.style.annotative);
    return made;
}

model::Insert newInsert(QJsonObject& object, const model::Document& document) {
    const QString name = object.take(QStringLiteral("block")).toString();
    auto block = document.findBlock(name.toStdString());
    if (!block) {
        refuse(said("There is no block “%1”").arg(name));
    }
    model::Insert made;
    made.block = std::move(block);
    return made;
}

geo::Table newTable(QJsonObject& object, const model::Document& document) {
    const auto rows = object.take(QStringLiteral("cells"));
    qsizetype columns = 0;
    for (const auto& row : rows.toArray()) {
        columns = std::max(columns, row.toArray().size());
    }
    if (columns == 0) {
        refuse(said("The table is empty"));
    }
    const auto& style = document.currentTableStyle();
    auto made = geo::Table::make(static_cast<std::size_t>(columns), static_cast<std::size_t>(rows.toArray().size()), 1.0, 1.0);
    made.style = style;
    made.title = object.take(QStringLiteral("title")).toBool();
    made.header = object.take(QStringLiteral("header")).toBool();
    if (object.contains(QStringLiteral("text_scale"))) {
        made.scale = positive(object.take(QStringLiteral("text_scale")), QStringLiteral("text_scale"));
    }
    std::ranges::fill(made.rows, made.scale * (style.dataHeight + 2.0 * style.margin));
    setCells(made, rows);
    if (const auto widths = object.take(QStringLiteral("column_widths")); widths.isArray()) {
        if (widths.toArray().size() != columns) {
            refuse(said("“column_widths” has to have as many values as the table has columns (%1)").arg(columns));
        }
        for (qsizetype c = 0; c < columns; ++c) {
            made.columns[static_cast<std::size_t>(c)] = positive(widths[c], QStringLiteral("column_widths"));
        }
    } else {
        fitColumns(made);
    }
    return made;
}

geo::Hatch newHatch(QJsonObject& object, const model::Document& document) {
    geo::Hatch made;
    if (const auto inside = object.take(QStringLiteral("point")); inside.isArray()) {
        auto loops = model::HatchBoundary{document}.around(point(inside, QStringLiteral("point")));
        if (!loops) {
            refuse(said("There is no closed area around this point"));
        }
        made.loops = std::move(*loops);
    } else {
        made.loops = model::outlinesOf(document, idsIn(object.take(QStringLiteral("around"))));
        if (made.loops.empty()) {
            refuse(said("The given objects do not enclose any area"));
        }
    }
    return made;
}

/// Shows the whole model, unless told otherwise.
model::SheetView newSheetView(QJsonObject& object, const model::Document& document) {
    if (document.currentSpace().isModel()) {
        refuse(said("A viewport is placed on a sheet: use “with layout:”"));
    }
    model::SheetView made;
    made.width = positive(object.value(QStringLiteral("width")), QStringLiteral("width"));
    made.height = positive(object.value(QStringLiteral("height")), QStringLiteral("height"));
    return made.showing(document.computeExtents(model::SpaceId::model()));
}

/// Takes from `object` what cannot be set later. Nothing is left to earlier
/// choices of the user, so that a new object is what the script said.
model::EntityGeometry newGeometry(QJsonObject& object, const model::Document& document) {
    const QString type = object.take(QStringLiteral("type")).toString();
    if (type == QStringLiteral("line")) {
        return geo::LineSegment{};
    }
    if (type == QStringLiteral("circle")) {
        return geo::Circle{};
    }
    if (type == QStringLiteral("arc")) {
        return geo::Arc{};
    }
    if (type == QStringLiteral("polyline")) {
        return geo::Polyline{};
    }
    if (type == QStringLiteral("point")) {
        return geo::Point{};
    }
    if (type == QStringLiteral("ellipse")) {
        return geo::Ellipse{};
    }
    if (type == QStringLiteral("text")) {
        geo::Text made;
        made.style = document.currentTextStyle();
        made.annotation = model::newAnnotation(document, made.style.annotative);
        return made;
    }
    if (type == QStringLiteral("attribute")) {
        geo::Text made;
        made.style = document.currentTextStyle();
        made.annotation = model::newAnnotation(document, made.style.annotative);
        const QString tag = object.take(QStringLiteral("tag")).toString();
        if (!model::isValidAttributeTag(tag.toStdString())) {
            refuse(said("“%1” cannot be the name of an attribute: a single word is needed").arg(tag));
        }
        made.setContent(tag.toStdString());
        made.attribute = geo::AttributeDefinition{};
        made.attribute->prompt = object.take(QStringLiteral("prompt")).toString().toStdString();
        made.attribute->defaultValue = object.take(QStringLiteral("default")).toString().toStdString();
        return made;
    }
    if (type == QStringLiteral("dimension")) {
        return newDimension(object, document);
    }
    if (type == QStringLiteral("insert")) {
        return newInsert(object, document);
    }
    if (type == QStringLiteral("table")) {
        return newTable(object, document);
    }
    if (type == QStringLiteral("hatch")) {
        return newHatch(object, document);
    }
    if (type == QStringLiteral("sheet_view")) {
        return newSheetView(object, document);
    }
    refuse(said("A script cannot add the object “%1” yet").arg(type));
}

} // namespace

ScriptDocument::ScriptDocument(model::Document drawing, std::string description)
    : work_{std::move(drawing)}
    , shown_{work_.currentSpace()}
    , changes_{std::make_unique<core::commands::CompositeCommand>(std::move(description))}
    , firstNew_{work_.entities().empty() ? 0 : work_.entities().back().id.value + 1}
    , linked_{std::ranges::any_of(work_.entities(), [](const auto& entity) { return entity.links != nullptr; })} {}

ScriptDocument::Answer ScriptDocument::call(const QString& method, const QJsonObject& params) {
    const bool changes = method == QStringLiteral("update") || method == QStringLiteral("remove") ||
                         (method == QStringLiteral("transform") && !params.value(QStringLiteral("copy")).toBool());
    if (!changes) {
        settle();
    }
    try {
        if (method == QStringLiteral("entities")) {
            return entities(params);
        }
        if (method == QStringLiteral("add")) {
            return add(params);
        }
        if (method == QStringLiteral("update")) {
            return update(params);
        }
        if (method == QStringLiteral("remove")) {
            return remove(params);
        }
        if (method == QStringLiteral("transform")) {
            return transform(params);
        }
        if (method == QStringLiteral("measure")) {
            return measure(params);
        }
        if (method == QStringLiteral("layers")) {
            return layers();
        }
        if (method == QStringLiteral("set_layer")) {
            return setLayer(params);
        }
        if (method == QStringLiteral("linetypes")) {
            return linetypes();
        }
        if (method == QStringLiteral("define_linetype")) {
            return defineLinetype(params);
        }
        if (method == QStringLiteral("layouts")) {
            return layouts();
        }
        if (method == QStringLiteral("add_layout")) {
            return addLayout(params);
        }
        if (method == QStringLiteral("set_layout")) {
            return setLayout(params);
        }
        if (method == QStringLiteral("remove_layout")) {
            return removeLayout(params);
        }
        if (method == QStringLiteral("use_space")) {
            return useSpace(params);
        }
        if (method == QStringLiteral("blocks")) {
            return blocks();
        }
        if (method == QStringLiteral("define_block")) {
            return defineBlock(params);
        }
    } catch (const BadRequest& bad) {
        return std::unexpected{bad.message};
    }
    return std::unexpected{said("Unknown request: %1").arg(method)};
}

std::unique_ptr<core::commands::Command> ScriptDocument::takeChanges() {
    settle();
    closeAdded();
    if (changes_ == nullptr || changes_->empty()) {
        return nullptr;
    }
    return std::move(changes_);
}

std::vector<const model::Entity*> ScriptDocument::added(std::size_t most) const {
    std::vector<const model::Entity*> out;
    const auto& all = work_.entities();
    const auto first = std::ranges::lower_bound(all, model::EntityId{firstNew_}, {}, &model::Entity::id);
    for (auto it = first; it != all.end() && out.size() < most; ++it) {
        if (it->space == shown_) {
            out.push_back(&*it);
        }
    }
    return out;
}

const model::Document& ScriptDocument::upToDate() {
    settle();
    return work_;
}

std::expected<std::vector<ScriptFiles::Page>, QString> ScriptDocument::pages(const QJsonObject& params, const QString& name) const {
    try {
        ScriptFiles::Page ofModel{.model = true};
        ofModel.sheet.name = name.toStdString();
        setSheet(ofModel.sheet, params);
        if (const auto scale = params.value(QStringLiteral("scale")); !scale.isNull() && !scale.isUndefined()) {
            ofModel.scale = viewScale(scale);
        }
        const auto black = params.value(QStringLiteral("monochrome"));
        const auto ofLayout = [&](model::Layout sheet) {
            sheet.monochrome = black.toBool(sheet.monochrome);
            return ScriptFiles::Page{.sheet = std::move(sheet)};
        };
        std::vector<ScriptFiles::Page> out;
        if (const auto spaces = params.value(QStringLiteral("spaces")); spaces.isArray()) {
            for (const auto& id : spaces.toArray()) {
                out.push_back(id.toInteger() == 0 ? ofModel : ofLayout(layoutNamedBy(id)));
            }
        } else {
            std::ranges::transform(work_.layouts(), std::back_inserter(out), ofLayout);
            if (out.empty()) {
                out.push_back(ofModel);
            }
        }
        if (out.empty()) {
            return std::unexpected{said("No sheet was chosen for the PDF file")};
        }
        return out;
    } catch (const BadRequest& bad) {
        return std::unexpected{bad.message};
    }
}

void ScriptDocument::apply(std::unique_ptr<core::commands::Command> command) {
    closeAdded();
    if (linked_ && !std::exchange(unsettled_, true)) {
        work_.watchChanges();
    }
    command->execute(work_);
    changes_->add(std::move(command));
}

void ScriptDocument::settle() {
    if (!std::exchange(unsettled_, false)) {
        return;
    }
    const auto put = [this](std::vector<model::Entity> after) {
        if (after.empty()) {
            return;
        }
        std::ranges::transform(after, std::back_inserter(touched_), &model::Entity::id);
        auto follow = std::make_unique<core::commands::FollowCommand>(work_, std::move(after));
        follow->execute(work_);
        changes_->add(std::move(follow));
    };
    for (auto now = work_.takeChanges(); !now.empty();) {
        auto after = model::followers(work_, now);
        now = model::furtherChanges(after);
        put(std::move(after));
    }
    put(model::textsWithNewFields(work_));
}

void ScriptDocument::closeAdded() {
    if (!added_.empty()) {
        changes_->add(std::make_unique<AddEntitiesCommand>(std::exchange(added_, {})));
    }
}

QJsonArray ScriptDocument::addAll(
    std::vector<AddEntitiesCommand::NewEntitySpec> specs, const std::vector<std::vector<model::EntityId>>& around
) {
    std::optional<model::BlockBehavior> ties; // copies are tied as the originals are
    if (work_.ties().ties() && std::ranges::any_of(specs, [](const auto& spec) { return spec.source.has_value(); })) {
        ties = work_.ties();
    }
    AddEntitiesCommand command{std::move(specs)};
    command.execute(work_);
    QJsonArray ids;
    for (const auto& entity : command.createdEntities()) {
        ids.append(static_cast<qint64>(entity.id.value));
        added_.push_back(entity);
        if (!entity.links && model::isLinkedWhenDrawn(entity.geometry)) { // from now on it follows what it is on
            const auto index = static_cast<std::size_t>(ids.size() - 1);
            added_.back().links = model::linksOf(work_, entity, around.empty() ? std::span<const model::EntityId>{} : around[index]);
            work_.setLinks(entity.id, added_.back().links);
            linked_ = linked_ || added_.back().links;
        }
    }
    if (ties && *ties != work_.ties()) {
        closeAdded();
        changes_->add(std::make_unique<core::commands::SetBlockBehaviorCommand>(work_.ties(), "Add objects"));
    }
    return ids;
}

std::expected<model::LayerId, QString> ScriptDocument::layerNamed(const QJsonValue& name) const {
    const QString wanted = name.toString();
    if (const auto* layer = work_.findLayerByName(wanted.toStdString())) {
        return layer->id;
    }
    return std::unexpected{said("There is no layer “%1”").arg(wanted)};
}

ScriptDocument::Answer ScriptDocument::entities(const QJsonObject& params) const {
    const auto type = params.value(QStringLiteral("type"));
    std::optional<model::LayerId> onLayer;
    if (const auto layer = params.value(QStringLiteral("layer")); layer.isString()) {
        const auto found = layerNamed(layer);
        if (!found) {
            return std::unexpected{found.error()};
        }
        onLayer = *found;
    }
    std::vector<std::uint64_t> ids;
    const bool chosen = params.contains(QStringLiteral("ids"));
    for (const auto& id : params.value(QStringLiteral("ids")).toArray()) {
        ids.push_back(static_cast<std::uint64_t>(id.toInteger()));
    }
    std::ranges::sort(ids);

    QJsonArray out;
    for (const auto& entity : work_.entities()) {
        if (chosen ? !std::ranges::binary_search(ids, entity.id.value) : entity.space != work_.currentSpace()) {
            continue;
        }
        const QString itsType = std::visit(TypeName{}, entity.geometry);
        if ((onLayer && entity.layerId != *onLayer) || (type.isString() && type.toString() != itsType)) {
            continue;
        }
        auto object = fields(entity.geometry);
        const auto* layer = work_.findLayer(entity.layerId);
        object.insert(QStringLiteral("id"), static_cast<qint64>(entity.id.value));
        object.insert(QStringLiteral("type"), itsType);
        object.insert(QStringLiteral("layer"), layer != nullptr ? text(layer->name) : QString{});
        object.insert(QStringLiteral("color"), entity.color.byLayer || entity.color.byBlock ? QJsonValue{} : hex(entity.color));
        object.insert(QStringLiteral("linetype"), linetypeName(work_, entity.linetype));
        object.insert(QStringLiteral("linetype_scale"), entity.linetypeScale);
        if (const auto words = core::commands::lineTextOf(work_.resolveEntityLinetype(entity))) {
            object.insert(QStringLiteral("line_text"), text(*words));
        }
        out.append(object);
    }
    return out;
}

ScriptDocument::Answer ScriptDocument::add(const QJsonObject& params) {
    std::vector<AddEntitiesCommand::NewEntitySpec> specs;
    std::vector<std::vector<model::EntityId>> around;
    for (const auto& value : params.value(QStringLiteral("objects")).toArray()) {
        auto object = value.toObject();
        std::ranges::sort(around.emplace_back(idsIn(object.value(QStringLiteral("around")))));
        auto spec = AddEntitiesCommand::NewEntitySpec{newGeometry(object, work_)};
        if (const auto layer = object.take(QStringLiteral("layer")); layer.isString()) {
            const auto found = layerNamed(layer);
            if (!found) {
                return std::unexpected{found.error()};
            }
            spec.layerId = *found;
        }
        if (object.contains(QStringLiteral("color"))) {
            spec.color = color(object.take(QStringLiteral("color")));
        }
        if (object.contains(QStringLiteral("linetype"))) {
            spec.linetype = linetypeNamed(work_, object.take(QStringLiteral("linetype")));
        }
        if (object.contains(QStringLiteral("linetype_scale"))) {
            spec.linetypeScale = positive(object.take(QStringLiteral("linetype_scale")), QStringLiteral("linetype_scale"));
        }
        spec.geometry = withFields(std::move(spec.geometry), object);
        if (auto* dimension = std::get_if<geo::Dimension>(&spec.geometry)) {
            dimension->viewFactor = model::viewFactorOf(work_, *dimension, work_.currentSpace());
        }
        specs.push_back(std::move(spec));
    }
    if (specs.empty()) {
        return QJsonArray{};
    }
    return addAll(std::move(specs), around);
}

std::expected<std::vector<model::Entity>, QString> ScriptDocument::changeable(const QJsonObject& params) const {
    std::vector<model::Entity> out;
    for (const auto& id : params.value(QStringLiteral("ids")).toArray()) {
        const auto* entity = work_.findEntity(model::EntityId{static_cast<std::uint64_t>(id.toInteger())});
        if (entity == nullptr) {
            return std::unexpected{said("This object is no longer in the drawing (id %1)").arg(id.toInteger())};
        }
        if (const auto* layer = work_.findLayer(entity->layerId); layer != nullptr && layer->locked) {
            return std::unexpected{said("Layer “%1” is locked").arg(text(layer->name))};
        }
        out.push_back(*entity);
    }
    // One twice would be changed twice.
    std::ranges::sort(out, {}, &model::Entity::id);
    const auto repeated = std::ranges::unique(out, {}, &model::Entity::id);
    out.erase(repeated.begin(), repeated.end());
    return out;
}

model::LinetypeId ScriptDocument::linetypeWithText(const model::Entity& entity, const QString& words) {
    const auto linetype = work_.resolveEntityLinetype(entity);
    const auto wanted = words.toStdString();
    if (!core::commands::lineTextOf(linetype) || !core::commands::isValidLineText(wanted)) {
        refuse(said("Linetype “%1” does not take the label “%2”").arg(text(linetype.name), words));
    }
    auto changed = core::commands::withLineText(work_, linetype, wanted);
    if (changed.id == model::LinetypeId{}) {
        const auto name = changed.name;
        apply(std::make_unique<core::commands::DefineLinetypeCommand>(std::move(changed)));
        return work_.findLinetypeByName(name)->id;
    }
    return changed.id;
}

ScriptDocument::Answer ScriptDocument::update(const QJsonObject& params) {
    auto before = changeable(params);
    if (!before) {
        return std::unexpected{before.error()};
    }
    auto after = *before;
    for (auto& entity : after) {
        auto set = params.value(QStringLiteral("set")).toObject();
        if (set.contains(QStringLiteral("layer"))) {
            const auto found = layerNamed(set.take(QStringLiteral("layer")));
            if (!found) {
                return std::unexpected{found.error()};
            }
            entity.layerId = *found;
        }
        if (set.contains(QStringLiteral("color"))) {
            entity.color = color(set.take(QStringLiteral("color")));
        }
        if (set.contains(QStringLiteral("linetype"))) {
            entity.linetype = linetypeNamed(work_, set.take(QStringLiteral("linetype")));
        }
        if (set.contains(QStringLiteral("linetype_scale"))) {
            entity.linetypeScale = positive(set.take(QStringLiteral("linetype_scale")), QStringLiteral("linetype_scale"));
        }
        if (const auto words = set.take(QStringLiteral("line_text")); !words.isUndefined()) {
            entity.linetype = linetypeWithText(entity, words.toVariant().toString());
        }
        entity.geometry = withFields(std::move(entity.geometry), set);
    }
    if (!after.empty()) {
        std::ranges::transform(after, std::back_inserter(touched_), &model::Entity::id);
        apply(std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(*before), std::move(after)));
    }
    return QJsonValue{};
}

ScriptDocument::Answer ScriptDocument::remove(const QJsonObject& params) {
    const auto objects = changeable(params);
    if (!objects) {
        return std::unexpected{objects.error()};
    }
    std::vector<model::EntityId> ids;
    std::ranges::transform(*objects, std::back_inserter(ids), &model::Entity::id);
    if (!ids.empty()) {
        touched_.insert(touched_.end(), ids.begin(), ids.end());
        apply(std::make_unique<core::commands::RemoveEntitiesCommand>(std::move(ids)));
    }
    return QJsonValue{};
}

ScriptDocument::Answer ScriptDocument::transform(const QJsonObject& params) {
    auto before = changeable(params);
    if (!before) {
        return std::unexpected{before.error()};
    }
    const QString kind = params.value(QStringLiteral("kind")).toString();
    const auto value = [&](const char* key) { return params.value(QString::fromLatin1(key)); };
    std::function<model::EntityGeometry(const model::EntityGeometry&)> change;
    if (kind == QStringLiteral("move")) {
        change = [by = point(value("by"), QStringLiteral("by"))](const auto& g) { return model::translateGeometry(g, by); };
    } else if (kind == QStringLiteral("rotate")) {
        change = [about = point(value("about"), QStringLiteral("about")), turn = angle(value("angle"), QStringLiteral("angle"))](
                     const auto& g
                 ) { return model::rotateGeometry(g, about, turn); };
    } else if (kind == QStringLiteral("scale")) {
        change = [about = point(value("about"), QStringLiteral("about")), factor = positive(value("factor"), QStringLiteral("factor"))](
                     const auto& g
                 ) { return model::scaleGeometry(g, about, factor); };
    } else if (kind == QStringLiteral("mirror")) {
        const auto a = point(value("a"), QStringLiteral("a"));
        const auto b = point(value("b"), QStringLiteral("b"));
        if (geo::areClose(a, b)) {
            return std::unexpected{said("The mirror line has no length")};
        }
        change = [a, b](const auto& g) { return model::mirrorGeometry(g, a, b); };
    } else {
        return std::unexpected{said("Unknown transformation: %1").arg(kind)};
    }

    QJsonArray ids;
    if (before->empty()) {
        return ids;
    }
    if (value("copy").toBool()) {
        std::vector<AddEntitiesCommand::NewEntitySpec> specs;
        for (const auto& entity : *before) {
            specs.push_back(AddEntitiesCommand::NewEntitySpec::like(entity, change(entity.geometry)));
        }
        return addAll(std::move(specs));
    }
    auto after = *before;
    for (auto& entity : after) {
        entity.geometry = change(entity.geometry);
        ids.append(static_cast<qint64>(entity.id.value));
        touched_.push_back(entity.id);
    }
    apply(std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(*before), std::move(after)));
    return ids;
}

ScriptDocument::Answer ScriptDocument::measure(const QJsonObject& params) const {
    const auto* entity = work_.findEntity(model::EntityId{static_cast<std::uint64_t>(params.value(QStringLiteral("id")).toInteger())});
    if (entity == nullptr) {
        return std::unexpected{said("This object is no longer in the drawing")};
    }
    QJsonObject out;
    const auto box = std::visit([](const auto& g) { return g.boundingBox(); }, entity->geometry);
    if (box.min.x <= box.max.x) {
        out.insert(QStringLiteral("bounds"), QJsonArray{json(box.min), json(box.max)});
    }
    if (const auto length = model::curveLength(entity->geometry)) {
        out.insert(QStringLiteral("length"), *length);
    }
    if (const auto area = model::measureArea(entity->geometry)) {
        out.insert(QStringLiteral("area"), area->area);
    }
    return out;
}

model::Layout ScriptDocument::layoutNamedBy(const QJsonValue& id) const {
    const auto* layout = work_.findLayout(model::SpaceId{static_cast<std::uint64_t>(id.toInteger())});
    if (layout == nullptr) {
        refuse(said("This layout is no longer in the drawing"));
    }
    return *layout;
}

ScriptDocument::Answer ScriptDocument::layouts() const {
    QJsonArray out;
    for (const auto& layout : work_.layouts()) {
        const auto room = layout.printable();
        out.append(QJsonObject{
            {QStringLiteral("id"), static_cast<qint64>(layout.id.value)},
            {QStringLiteral("name"), text(layout.name)},
            {QStringLiteral("width"), layout.width},
            {QStringLiteral("height"), layout.height},
            {QStringLiteral("margin"), layout.margin},
            {QStringLiteral("monochrome"), layout.monochrome},
            {QStringLiteral("printable"), QJsonArray{json(room.min), json(room.max)}},
        });
    }
    return out;
}

ScriptDocument::Answer ScriptDocument::addLayout(const QJsonObject& params) {
    auto layout = work_.makeLayout();
    if (const auto name = params.value(QStringLiteral("name")).toString(); !name.isEmpty()) {
        setLayoutName(layout, name, work_);
    }
    setSheet(layout, params);
    const auto id = static_cast<qint64>(layout.id.value);
    if (params.value(QStringLiteral("view")).toBool()) {
        apply(core::commands::addLayout(work_, std::move(layout)));
    } else {
        auto all = work_.layouts();
        all.push_back(std::move(layout));
        apply(std::make_unique<core::commands::SetLayoutsCommand>(std::move(all)));
    }
    return id;
}

ScriptDocument::Answer ScriptDocument::setLayout(const QJsonObject& params) {
    auto layout = layoutNamedBy(params.value(QStringLiteral("id")));
    const auto set = params.value(QStringLiteral("set")).toObject();
    if (const auto name = set.value(QStringLiteral("name")); !name.isUndefined()) {
        setLayoutName(layout, name.toString(), work_);
    }
    setSheet(layout, set);
    auto all = work_.layouts();
    *std::ranges::find(all, layout.id, &model::Layout::id) = layout;
    apply(std::make_unique<core::commands::SetLayoutsCommand>(std::move(all)));
    return QJsonValue{};
}

ScriptDocument::Answer ScriptDocument::removeLayout(const QJsonObject& params) {
    apply(core::commands::removeLayout(work_, layoutNamedBy(params.value(QStringLiteral("id"))).id));
    return QJsonValue{};
}

ScriptDocument::Answer ScriptDocument::useSpace(const QJsonObject& params) {
    const auto id = params.value(QStringLiteral("id"));
    const auto before = static_cast<qint64>(work_.currentSpace().value);
    work_.setCurrentSpace(id.toInteger() == 0 ? model::SpaceId::model() : layoutNamedBy(id).id);
    return before;
}

ScriptDocument::Answer ScriptDocument::blocks() const {
    QJsonArray out;
    for (const auto& block : work_.blocks()) {
        QJsonArray tags;
        for (const auto* definition : model::attributesOf(*block)) {
            tags.append(text(definition->content));
        }
        out.append(QJsonObject{{QStringLiteral("name"), text(block->name)}, {QStringLiteral("attributes"), tags}});
    }
    return out;
}

ScriptDocument::Answer ScriptDocument::defineBlock(const QJsonObject& params) {
    const QString name = params.value(QStringLiteral("name")).toString().trimmed();
    if (!model::isValidBlockName(name.toStdString())) {
        return std::unexpected{said("“%1” cannot be the name of a block").arg(name)};
    }
    if (work_.findBlock(name.toStdString()) && !params.value(QStringLiteral("replace")).toBool()) {
        return std::unexpected{said("Block “%1” already exists").arg(name)};
    }
    if (const auto known = work_.findBlock(name.toStdString()); known && !known->traits.file.empty()) {
        return std::unexpected{said("“%1” is an underlay from a file, not a block").arg(name)};
    }
    const auto objects = changeable(params);
    if (!objects) {
        return std::unexpected{objects.error()};
    }
    if (objects->empty() ||
        std::ranges::any_of(*objects, [](const auto& e) { return std::holds_alternative<model::SheetView>(e.geometry); })) {
        return std::unexpected{said("A block needs objects, and a viewport cannot be one of them")};
    }
    std::vector<model::EntityId> ids;
    std::ranges::transform(*objects, std::back_inserter(ids), &model::Entity::id);
    ids = model::inDrawOrder(work_, ids);
    std::vector<model::Entity> contents;
    for (const auto id : ids) {
        contents.push_back(*work_.findEntity(id));
    }
    model::BlockTraits traits;
    const auto sign = params.value(QStringLiteral("sign")).toString(QStringLiteral("symbol")).toStdString();
    const auto kind = std::ranges::find(kSigns, sign, [](const auto& pair) { return pair.second; });
    if (kind == kSigns.end()) {
        return std::unexpected{said("Unknown kind of sign: %1").arg(text(sign))};
    }
    traits.sign = kind->first;
    if (traits.sign != model::SignKind::Symbol &&
        std::ranges::none_of(contents, [](const auto& e) { return std::holds_alternative<geo::Polyline>(e.geometry); })) {
        return std::unexpected{said("A line or area sign needs a polyline that shows how to draw it")};
    }
    if (traits.sign == model::SignKind::Slope) {
        const auto polylines = std::ranges::count_if(contents, [](const auto& e) { return std::holds_alternative<geo::Polyline>(e.geometry); });
        if (polylines < 2 || std::ranges::none_of(contents, [](const auto& e) { return std::holds_alternative<geo::LineSegment>(e.geometry); })) {
            return std::unexpected{said("A slope sign needs two polylines, the top and the bottom one, and a line that shows the stroke")};
        }
    }
    auto block = model::makeBlock(
        name.toStdString(), point(params.value(QStringLiteral("base")), QStringLiteral("base")), std::move(contents), std::move(traits)
    );
    if (!work_.canDefineBlock(block)) {
        return std::unexpected{said("Block “%1” cannot contain itself").arg(name)};
    }
    apply(std::make_unique<core::commands::DefineBlockCommand>(std::move(block)));
    apply(std::make_unique<core::commands::RemoveEntitiesCommand>(std::move(ids)));
    return QJsonValue{};
}

ScriptDocument::Answer ScriptDocument::linetypes() const {
    QJsonArray out;
    std::ranges::transform(work_.linetypes(), std::back_inserter(out), [](const auto& linetype) { return text(linetype.name); });
    return out;
}

ScriptDocument::Answer ScriptDocument::defineLinetype(const QJsonObject& params) {
    model::Linetype made;
    made.name = params.value(QStringLiteral("name")).toString().trimmed().toStdString();
    made.description = params.value(QStringLiteral("description")).toString().toStdString();
    if (made.name.empty() || made.name == "Continuous") {
        return std::unexpected{said("“%1” cannot be the name of a linetype").arg(text(made.name))};
    }
    if (work_.findLinetypeByName(made.name) != nullptr && !params.value(QStringLiteral("replace")).toBool()) {
        return std::unexpected{said("Linetype “%1” already exists").arg(text(made.name))};
    }
    for (const auto& dash : params.value(QStringLiteral("pattern")).toArray()) {
        made.pattern.dashes.push_back(number(dash, QStringLiteral("pattern")));
    }
    if (!(geo::patternLength(made.pattern.dashes) > geo::kDefaultEps) || made.pattern.dashes.front() < 0.0) {
        return std::unexpected{said("A line pattern starts with a dash or a dot and has some length")};
    }
    const auto marks = params.value(QStringLiteral("marks")).toArray();
    if (marks.size() > kMostOfMarks) {
        return std::unexpected{said("A linetype can have at most %1 marks").arg(kMostOfMarks)};
    }
    for (const auto& mark : marks) {
        made.pattern.marks.push_back(lineMark(mark.toObject()));
    }
    made.pattern.fromEnds = params.value(QStringLiteral("from_ends")).toBool();
    apply(std::make_unique<core::commands::DefineLinetypeCommand>(std::move(made)));
    return QJsonValue{};
}

ScriptDocument::Answer ScriptDocument::layers() const {
    QJsonArray out;
    for (const auto& layer : work_.layers()) {
        out.append(QJsonObject{
            {QStringLiteral("name"), text(layer.name)},
            {QStringLiteral("color"), hex(layer.color)},
            {QStringLiteral("visible"), layer.visible},
            {QStringLiteral("frozen"), layer.frozen},
            {QStringLiteral("locked"), layer.locked},
            {QStringLiteral("printed"), layer.printed},
            {QStringLiteral("lineweight"), layer.lineweight.hundredths < 0 ? QJsonValue{} : QJsonValue{layer.lineweight.hundredths / 100.0}},
            {QStringLiteral("linetype"), linetypeName(work_, layer.linetype)},
            {QStringLiteral("current"), layer.id == work_.activeLayerId()},
        });
    }
    return out;
}

ScriptDocument::Answer ScriptDocument::setLayer(const QJsonObject& params) {
    const std::string name = params.value(QStringLiteral("name")).toString().trimmed().toStdString();
    if (name.empty()) {
        return std::unexpected{said("A layer needs a name")};
    }
    auto table = work_.layers();
    const auto* known = work_.findLayerByName(name);
    const auto id = known != nullptr ? known->id : model::LayerId{std::ranges::max(table, {}, &model::Layer::id).id.value + 1};
    if (known == nullptr) {
        if (!params.value(QStringLiteral("create")).toBool()) {
            return std::unexpected{said("There is no layer “%1”").arg(text(name))};
        }
        table.push_back(model::Layer{id, name});
    }
    auto& layer = *std::ranges::find(table, id, &model::Layer::id);
    const auto set = params.value(QStringLiteral("set")).toObject();
    if (const auto its = set.value(QStringLiteral("color")); its.isString()) {
        layer.color = color(its);
    }
    layer.visible = set.value(QStringLiteral("visible")).toBool(layer.visible);
    layer.frozen = set.value(QStringLiteral("frozen")).toBool(layer.frozen);
    layer.locked = set.value(QStringLiteral("locked")).toBool(layer.locked);
    layer.printed = set.value(QStringLiteral("printed")).toBool(layer.printed);
    if (const auto its = set.value(QStringLiteral("lineweight")); its.isNull()) {
        layer.lineweight = model::Lineweight::standard();
    } else if (!its.isUndefined()) {
        const auto hundredths = qRound(its.toDouble(-1.0) * 100.0);
        if (!std::ranges::contains(model::kLineweights, hundredths)) {
            return std::unexpected{said("There is no such lineweight. Available ones are for example 0.13, 0.18, 0.25, 0.35, 0.5 and 0.7 mm")};
        }
        layer.lineweight = model::Lineweight{hundredths};
    }
    if (const auto its = set.value(QStringLiteral("linetype")); !its.isUndefined()) {
        layer.linetype = its.isNull() ? model::LinetypeId::continuous() : linetypeNamed(work_, its);
    }
    const auto active = set.value(QStringLiteral("current")).toBool() ? id : work_.activeLayerId();
    if (layer.frozen && active == id) {
        return std::unexpected{said("The current layer cannot be frozen")};
    }
    if (table != work_.layers() || active != work_.activeLayerId()) {
        apply(std::make_unique<core::commands::SetLayersCommand>(work_.layers(), work_.activeLayerId(), std::move(table), active));
    }
    return QJsonValue{};
}

} // namespace pongocad::automation
