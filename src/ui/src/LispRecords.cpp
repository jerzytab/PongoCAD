#include "LispRecords.hpp"

#include "Translated.hpp"

#include <pongocad/core/model/Annotations.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Names.hpp>
#include <pongocad/io/dxf/AciColors.hpp>
#include <pongocad/io/dxf/DxfText.hpp>

#include <QString>

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

namespace pongocad::ui {

namespace geo = core::geometry;
namespace model = core::model;
namespace dxf = io::dxf;
using lisp::Group;
using lisp::Record;
using Done = std::expected<bool, std::string>;

namespace {

lisp::Point point(const geo::Vec2& p) { return {p.x, p.y, 0.0}; }
lisp::Point upwards() { return {0.0, 0.0, 1.0}; }
Group whole(int code, int value) { return {code, std::int32_t{value}}; }
double turned(geo::Angle angle) { return angle.normalizedTwoPi().radians(); }

std::optional<double> numberAt(const Group& group) {
    if (const auto* number = std::get_if<std::int32_t>(&group.value)) {
        return static_cast<double>(*number);
    }
    const auto* real = std::get_if<double>(&group.value);
    return real != nullptr && std::isfinite(*real) ? std::optional{*real} : std::nullopt;
}
std::optional<double> number(const Record& record, int code) {
    const auto* group = lisp::groupOf(record, code);
    return group != nullptr ? numberAt(*group) : std::nullopt;
}
std::optional<int> integer(const Record& record, int code) {
    const auto value = number(record, code);
    return value ? std::optional{static_cast<int>(std::clamp(*value, -2e9, 2e9))} : std::nullopt;
}
const std::string* text(const Record& record, int code) {
    const auto* group = lisp::groupOf(record, code);
    return group != nullptr ? std::get_if<std::string>(&group->value) : nullptr;
}
std::optional<geo::Vec2> placeAt(const Group& group) {
    const auto* place = std::get_if<lisp::Point>(&group.value);
    return place != nullptr && std::isfinite((*place)[0]) && std::isfinite((*place)[1]) ? std::optional{geo::Vec2{(*place)[0], (*place)[1]}} : std::nullopt;
}
std::optional<geo::Vec2> place(const Record& record, int code) {
    const auto* group = lisp::groupOf(record, code);
    return group != nullptr ? placeAt(*group) : std::nullopt;
}
template <typename Field, typename Value>
void put(Field& field, const std::optional<Value>& value) {
    if (value) {
        field = *value;
    }
}
std::string cannot(const QString& why) { return why.toStdString(); }

// Reading

struct Writer {
    const model::Document& document;
    const model::Entity& entity;
    Record& out;

    void kind(const char* name, const char* subclass) {
        out.push_back({0, std::string{name}});
        out.push_back({100, std::string{"AcDbEntity"}});
        const auto* layout = document.findLayout(entity.space);
        out.push_back(whole(67, entity.space.isModel() ? 0 : 1));
        out.push_back({410, layout != nullptr ? layout->name : std::string{"Model"}});
        const auto* layer = document.findLayer(entity.layerId);
        out.push_back({8, layer != nullptr ? layer->name : std::string{"0"}});
        if (const auto* linetype = document.findLinetype(entity.linetype); !entity.linetype.isByLayer() && linetype != nullptr) {
            out.push_back({6, linetype->name});
        }
        color(entity.color);
        if (!entity.lineweight.isByLayer()) {
            out.push_back(whole(370, entity.lineweight.hundredths));
        }
        if (entity.linetypeScale != 1.0) {
            out.push_back({48, entity.linetypeScale});
        }
        out.push_back({100, std::string{subclass}});
    }
    void color(const model::ColorRgb& color) {
        if (color.byLayer) {
            return;
        }
        out.push_back(whole(62, color.byBlock ? 0 : dxf::nearestAci(color)));
        if (!color.byBlock && !dxf::isAciColor(color)) {
            out.push_back(whole(420, (color.r << 16) + (color.g << 8) + color.b));
        }
    }
    void up() { out.push_back({210, upwards()}); }

    void operator()(const geo::LineSegment& line) {
        kind("LINE", "AcDbLine");
        out.push_back({10, point(line.start)});
        out.push_back({11, point(line.end)});
        up();
    }
    void operator()(const geo::Circle& circle) {
        kind("CIRCLE", "AcDbCircle");
        out.push_back({10, point(circle.center)});
        out.push_back({40, circle.radius});
        up();
    }
    void operator()(const geo::Arc& arc) {
        kind("ARC", "AcDbCircle");
        out.push_back({10, point(arc.center)});
        out.push_back({40, arc.radius});
        up();
        out.push_back({100, std::string{"AcDbArc"}});
        out.push_back({50, turned(arc.startAngle)});
        out.push_back({51, turned(arc.endAngle)});
    }
    void vertices(const geo::Polyline& polyline) {
        for (const auto& vertex : polyline.vertices) {
            out.push_back({10, lisp::FlatPoint{vertex.position.x, vertex.position.y}});
            out.push_back({40, vertex.startWidth});
            out.push_back({41, vertex.endWidth});
            out.push_back({42, vertex.bulge});
        }
    }
    void operator()(const geo::Polyline& polyline) {
        kind("LWPOLYLINE", "AcDbPolyline");
        out.push_back(whole(90, static_cast<int>(polyline.vertices.size())));
        out.push_back(whole(70, polyline.closed ? 1 : 0));
        const double width = polyline.vertices.empty() ? 0.0 : polyline.vertices.front().startWidth;
        if (std::ranges::all_of(polyline.vertices, [&](const auto& vertex) { return vertex.startWidth == width && vertex.endWidth == width; })) {
            out.push_back({43, width});
        }
        out.push_back({38, 0.0});
        out.push_back({39, 0.0});
        vertices(polyline);
        up();
    }
    void operator()(const geo::Point& at) {
        kind("POINT", "AcDbPoint");
        out.push_back({10, point(at.position)});
        up();
        out.push_back({50, 0.0});
    }
    void operator()(const geo::Ellipse& ellipse) {
        kind("ELLIPSE", "AcDbEllipse");
        out.push_back({10, point(ellipse.center)});
        out.push_back({11, point(ellipse.majorAxis)});
        up();
        out.push_back({40, ellipse.ratio});
        out.push_back({41, ellipse.isFull() ? 0.0 : turned(ellipse.startParam)});
        out.push_back({42, ellipse.isFull() ? geo::kTwoPi : turned(ellipse.startParam) + ellipse.sweepRadians()});
    }
    void operator()(const geo::Text& words) {
        if (words.attribute || (words.columnWidth <= 0.0 && dxf::fitsText(words))) {
            line(words, words.attribute ? "ATTDEF" : "TEXT", words.attribute ? words.attribute->defaultValue : dxf::writeText(words));
            if (words.attribute) {
                out.push_back({100, std::string{"AcDbAttributeDefinition"}});
                out.push_back({3, words.attribute->prompt});
                out.push_back({2, words.content});
                out.push_back(whole(70, words.attribute->hidden ? 1 : 0));
            }
            return;
        }
        kind("MTEXT", "AcDbMText");
        out.push_back({10, point(words.position)});
        out.push_back({40, words.height});
        out.push_back({41, words.columnWidth});
        const int row = words.alignV == geo::TextAlignV::Top ? 0 : words.alignV == geo::TextAlignV::Middle ? 1 : 2;
        out.push_back(whole(71, row * 3 + static_cast<int>(words.alignH) + 1));
        out.push_back(whole(72, 5));
        auto content = dxf::writeMText(words);
        constexpr std::size_t kPart = 250;
        while (content.size() > kPart) {
            std::size_t end = kPart;
            while (end > 1 && (static_cast<unsigned char>(content[end]) & 0xC0U) == 0x80U) { // within a letter
                --end;
            }
            out.push_back({3, content.substr(0, end)});
            content.erase(0, end);
        }
        out.push_back({1, content});
        out.push_back({7, words.style.name});
        up();
        out.push_back({11, point(geo::Vec2{std::cos(words.rotation.radians()), std::sin(words.rotation.radians())})});
        out.push_back({50, turned(words.rotation)});
        out.push_back(whole(73, 1));
        out.push_back({44, words.spacingFactor});
    }
    void line(const geo::Text& words, const char* name, const std::string& shown) {
        kind(name, "AcDbText");
        const bool plain = words.alignH == geo::TextAlignH::Left && words.alignV == geo::TextAlignV::Baseline;
        out.push_back({10, point(plain ? words.position : words.lineOrigin(0))});
        out.push_back({40, words.height});
        out.push_back({1, shown});
        out.push_back({50, turned(words.rotation)});
        out.push_back({41, words.shownWidthFactor()});
        out.push_back({51, words.shownOblique().radians()});
        out.push_back({7, words.style.name});
        out.push_back(whole(71, 0));
        out.push_back(whole(72, static_cast<int>(words.alignH)));
        out.push_back({11, plain ? lisp::Point{} : point(words.position)});
        up();
        out.push_back(whole(73, static_cast<int>(words.alignV)));
    }
    void operator()(const geo::Dimension& dimension) {
        using Kind = geo::DimensionKind;
        kind(dimension.kind == Kind::ArcLength ? "ARC_DIMENSION" : dimension.kind == Kind::JoggedRadius ? "LARGE_RADIAL_DIMENSION" : "DIMENSION", "AcDbDimension");
        const auto parts = dimension.parts();
        const bool line = dimension.kind == Kind::Linear || dimension.kind == Kind::Aligned;
        out.push_back({10, point(dimension.kind == Kind::Radius ? dimension.first : dimension.linePoint)});
        out.push_back({11, point(parts.text.frameCenter())});
        int type = 0;
        switch (dimension.kind) {
            case Kind::Linear: break;
            case Kind::Aligned: type = 1; break;
            case Kind::Diameter: type = 3; break;
            case Kind::Radius:
            case Kind::JoggedRadius: type = 4; break;
            case Kind::Angular:
            case Kind::ArcLength: type = 5; break;
            case Kind::Ordinate: type = 6; break;
        }
        constexpr int kOwnBlock = 32;
        out.push_back(whole(70, type + kOwnBlock));
        out.push_back({1, dimension.text});
        out.push_back({42, dimension.value()});
        out.push_back({3, dimension.style.name});
        out.push_back({13, point(dimension.first)});
        out.push_back({14, point(dimension.second)});
        if (!line) {
            out.push_back({15, point(dimension.kind == Kind::Radius ? dimension.second : dimension.vertex)});
        }
        out.push_back({50, dimension.kind == Kind::Linear ? turned(dimension.rotation) : 0.0});
    }
    void operator()(const geo::Leader&) { kind("MULTILEADER", "AcDbMLeader"); }
    void operator()(const geo::Table&) { kind("ACAD_TABLE", "AcDbTable"); }
    void operator()(const geo::Hatch& hatch) {
        if (hatch.cover) {
            kind("WIPEOUT", "AcDbWipeout");
            return;
        }
        kind("HATCH", "AcDbHatch");
        out.push_back({10, lisp::Point{}});
        up();
        out.push_back({2, hatch.pattern.name});
        out.push_back(whole(70, hatch.pattern.isSolid() ? 1 : 0));
        out.push_back(whole(71, 0));
        out.push_back(whole(91, static_cast<int>(hatch.loops.size())));
        for (const auto& loop : hatch.loops) {
            out.push_back(whole(92, 3)); // an outer polyline
            out.push_back(whole(72, 1));
            out.push_back(whole(73, 1));
            out.push_back(whole(93, static_cast<int>(loop.vertices.size())));
            for (const auto& vertex : loop.vertices) {
                out.push_back({10, lisp::FlatPoint{vertex.position.x, vertex.position.y}});
                out.push_back({42, vertex.bulge});
            }
            out.push_back(whole(97, 0));
        }
        out.push_back(whole(75, 0));
        out.push_back(whole(76, 1));
        if (!hatch.pattern.isSolid()) {
            out.push_back({52, turned(hatch.rotation)});
            out.push_back({41, hatch.scale});
        }
    }
    void operator()(const geo::Spline& spline) {
        kind("SPLINE", "AcDbSpline");
        up();
        constexpr int kClosed = 1;
        constexpr int kRational = 4;
        constexpr int kPlanar = 8;
        out.push_back(whole(70, kPlanar + (spline.closed ? kClosed : 0) + (spline.weights.empty() ? 0 : kRational)));
        out.push_back(whole(71, spline.degree));
        out.push_back(whole(72, static_cast<int>(spline.knots.size())));
        out.push_back(whole(73, static_cast<int>(spline.controls.size())));
        out.push_back(whole(74, static_cast<int>(spline.fitPoints.size())));
        std::ranges::for_each(spline.knots, [&](double knot) { out.push_back({40, knot}); });
        for (std::size_t i = 0; i < spline.controls.size(); ++i) {
            out.push_back({10, point(spline.controls[i])});
            if (i < spline.weights.size()) {
                out.push_back({41, spline.weights[i]});
            }
        }
        std::ranges::for_each(spline.fitPoints, [&](const auto& fit) { out.push_back({11, point(fit)}); });
    }
    void operator()(const geo::Region&) { kind("REGION", "AcDbModelerGeometry"); }
    void operator()(const geo::ConstructionLine& line) {
        kind(line.ray ? "RAY" : "XLINE", line.ray ? "AcDbRay" : "AcDbXline");
        out.push_back({10, point(line.base)});
        out.push_back({11, point(line.direction)});
    }
    void operator()(const model::Insert& insert) {
        kind("INSERT", "AcDbBlockReference");
        if (insert.block != nullptr && !model::attributesOf(*insert.block).empty()) {
            out.push_back(whole(66, 1));
        }
        out.push_back({2, insert.blockName()});
        out.push_back({10, point(insert.position)});
        out.push_back({41, insert.scaleX});
        out.push_back({42, insert.scaleY});
        out.push_back({43, std::abs(insert.scaleX)});
        out.push_back({50, turned(insert.rotation)});
        out.push_back(whole(70, 0));
        out.push_back(whole(71, 0));
        out.push_back({44, 0.0});
        out.push_back({45, 0.0});
        up();
    }
    void operator()(const model::SheetView&) { kind("VIEWPORT", "AcDbViewport"); }
    void operator()(const model::RasterImage&) { kind("IMAGE", "AcDbRasterImage"); }
    void operator()(const model::Multiline&) { kind("MLINE", "AcDbMline"); }
};

// Changing

/// The colour that 62 and 420 say; nothing when they are not there.
std::expected<std::optional<model::ColorRgb>, bool> colorIn(const Record& record) {
    constexpr int kByLayer = 256;
    if (const auto exact = integer(record, 420)) {
        const auto part = [&](int shift) { return static_cast<std::uint8_t>((static_cast<unsigned>(*exact) >> static_cast<unsigned>(shift)) & 0xFFU); };
        return model::ColorRgb{part(16), part(8), part(0)};
    }
    const auto index = integer(record, 62);
    if (!index) {
        return std::optional<model::ColorRgb>{};
    }
    if (*index == kByLayer) {
        return model::ColorRgb::fromByLayer();
    }
    if (*index == 0) {
        return model::ColorRgb::fromByBlock();
    }
    return *index > 0 && *index < kByLayer ? std::expected<std::optional<model::ColorRgb>, bool>{dxf::aciToRgb(*index)} : std::unexpected{false};
}

Done linetypeFrom(const model::Document& document, const Record& record, model::LinetypeId& out) {
    if (const auto* name = text(record, 6)) {
        const auto upper = QString::fromStdString(*name).toUpper();
        if (upper == QStringLiteral("BYLAYER")) {
            out = model::LinetypeId::byLayer();
        } else if (const auto* found = document.findLinetypeByName(*name)) {
            out = found->id;
        } else {
            return false;
        }
    }
    return true;
}
bool lineweightFrom(const Record& record, model::Lineweight& out) {
    if (const auto weight = integer(record, 370)) {
        if (*weight != model::Lineweight::kByLayer && *weight != model::Lineweight::kDefault && !std::ranges::contains(model::kLineweights, *weight)) {
            return false;
        }
        out.hundredths = *weight;
    }
    return true;
}

Done takeLooks(const model::Document& document, const Record& record, model::Entity& entity) {
    if (lisp::groupOf(record, -3) != nullptr) {
        return std::unexpected{cannot(tl("PongoCAD does not keep extended data (group -3)."))};
    }
    if (const auto* name = text(record, 8)) {
        const auto* layer = layerNamed(document, *name);
        if (layer == nullptr) {
            return false;
        }
        entity.layerId = layer->id;
    }
    const auto color = colorIn(record);
    if (!color) {
        return false;
    }
    if (*color) {
        entity.color = **color;
    }
    if (const auto scale = number(record, 48)) {
        if (!(*scale > 0.0)) {
            return false;
        }
        entity.linetypeScale = *scale;
    }
    if (const auto* name = text(record, 410)) {
        const auto* layout = document.findLayoutByName(*name);
        if (layout != nullptr || QString::fromStdString(*name).toUpper() == QStringLiteral("MODEL")) {
            entity.space = layout != nullptr ? layout->id : model::SpaceId::model();
        }
    }
    return lineweightFrom(record, entity.lineweight) ? linetypeFrom(document, record, entity.linetype) : Done{false};
}

struct Changer {
    const model::Document& document;
    const Record& record;

    Done operator()(geo::LineSegment& line) const {
        put(line.start, place(record, 10));
        put(line.end, place(record, 11));
        return true;
    }
    Done operator()(geo::Circle& circle) const {
        put(circle.center, place(record, 10));
        put(circle.radius, number(record, 40));
        return circle.radius > 0.0;
    }
    Done operator()(geo::Arc& arc) const {
        put(arc.center, place(record, 10));
        put(arc.radius, number(record, 40));
        angle(arc.startAngle, 50);
        angle(arc.endAngle, 51);
        return arc.radius > 0.0;
    }
    /// Those after `from`, each with what follows it.
    static std::vector<geo::PolylineVertex> verticesIn(std::span<const Group> groups, double width) {
        std::vector<geo::PolylineVertex> out;
        for (const auto& group : groups) {
            if (group.code == 10) {
                if (const auto at = placeAt(group)) {
                    out.emplace_back(*at, 0.0, width, width);
                }
            } else if (const auto value = numberAt(group); value && !out.empty()) {
                auto& last = out.back();
                (group.code == 40 ? last.startWidth : group.code == 41 ? last.endWidth : group.code == 42 ? last.bulge : width) = *value;
            }
        }
        return out;
    }
    Done operator()(geo::Polyline& polyline) const {
        if (const auto flags = integer(record, 70)) {
            polyline.closed = (*flags & 1) != 0;
        }
        const auto width = number(record, 43);
        if (auto vertices = verticesIn(record, width.value_or(0.0)); !vertices.empty()) {
            polyline.vertices = std::move(vertices);
        }
        if (width) { // the same all along goes before the ones of the vertices
            for (auto& vertex : polyline.vertices) {
                vertex.startWidth = vertex.endWidth = *width;
            }
        }
        return polyline.vertices.size() >= 2
            && std::ranges::all_of(polyline.vertices, [](const auto& vertex) { return vertex.startWidth >= 0.0 && vertex.endWidth >= 0.0; });
    }
    Done operator()(geo::Point& at) const {
        put(at.position, place(record, 10));
        return true;
    }
    Done operator()(geo::Ellipse& ellipse) const {
        put(ellipse.center, place(record, 10));
        put(ellipse.majorAxis, place(record, 11));
        put(ellipse.ratio, number(record, 40));
        angle(ellipse.startParam, 41);
        angle(ellipse.endParam, 42);
        if (ellipse.isFull()) {
            ellipse.startParam = ellipse.endParam = {};
        }
        return ellipse.ratio > 0.0 && ellipse.ratio <= 1.0 && ellipse.majorAxis.length() > geo::kDefaultEps;
    }
    Done operator()(geo::Text& words) const {
        const auto* kind = text(record, 0);
        const bool paragraph = kind != nullptr ? *kind == "MTEXT" : words.columnWidth > 0.0;
        if (const auto* name = text(record, 7)) {
            const auto* style = document.findTextStyle(*name);
            if (style == nullptr) {
                return false;
            }
            words.style = *style;
        }
        put(words.height, number(record, 40));
        angle(words.rotation, 50);
        if (!(words.height > 0.0)) {
            return false;
        }
        return paragraph ? mtext(words) : line(words);
    }
    Done mtext(geo::Text& words) const {
        put(words.position, place(record, 10));
        if (const auto along = place(record, 11); along && lisp::groupOf(record, 50) == nullptr && along->length() > geo::kDefaultEps) {
            words.rotation = along->angle();
        }
        if (const auto attach = integer(record, 71)) {
            if (*attach < 1 || *attach > 9) {
                return false;
            }
            words.alignH = static_cast<geo::TextAlignH>((*attach - 1) % 3);
            words.alignV = *attach <= 3 ? geo::TextAlignV::Top : *attach <= 6 ? geo::TextAlignV::Middle : geo::TextAlignV::Bottom;
        }
        if (const auto width = number(record, 41)) {
            words.columnWidth = std::max(*width, 0.0);
        }
        if (const auto spacing = number(record, 44); spacing && *spacing > 0.0) {
            words.spacingFactor = *spacing;
        }
        if (lisp::groupOf(record, 1) != nullptr) {
            std::string content;
            for (const auto& group : record) {
                const auto* part = std::get_if<std::string>(&group.value);
                content += part != nullptr && (group.code == 1 || group.code == 3) ? *part : std::string{};
            }
            if (content != dxf::writeMText(words)) { // else fields and formats stay as they are
                dxf::readMText(content, words);
            }
        }
        return true;
    }
    Done line(geo::Text& words) const {
        if (const auto across = integer(record, 72)) {
            constexpr int kAligned = 3;
            constexpr int kMiddle = 4;
            if (*across == kAligned || *across > kMiddle || *across < 0) {
                return std::unexpected{cannot(tl("PongoCAD does not have texts fitted between two points."))};
            }
            words.alignH = *across == kMiddle ? geo::TextAlignH::Center : static_cast<geo::TextAlignH>(*across);
            words.alignV = *across == kMiddle ? geo::TextAlignV::Middle : words.alignV;
        }
        if (const auto along = integer(record, 73); along && *along >= 0 && *along <= 3 && integer(record, 72) != 4) {
            words.alignV = static_cast<geo::TextAlignV>(*along);
        }
        const bool plain = words.alignH == geo::TextAlignH::Left && words.alignV == geo::TextAlignV::Baseline;
        put(words.position, place(record, plain ? 10 : 11));
        if (const auto width = number(record, 41); width && *width > 0.0) {
            words.setWidthFactor(*width);
        }
        if (const auto slant = number(record, 51)) {
            words.setOblique(dxf::obliqueFrom(*slant * 180.0 / geo::kPi));
        }
        if (words.attribute) {
            const auto take = [&](int code, std::string& out) {
                const auto* value = text(record, code);
                out = value != nullptr ? *value : out;
            };
            take(1, words.attribute->defaultValue);
            take(3, words.attribute->prompt);
            if (const auto* tag = text(record, 2)) {
                if (!model::isValidAttributeTag(*tag)) {
                    return false;
                }
                words.setContent(*tag);
            }
            if (const auto flags = integer(record, 70)) {
                words.attribute->hidden = (*flags & 1) != 0;
            }
        } else if (const auto* content = text(record, 1); content != nullptr && *content != dxf::writeText(words)) {
            dxf::readText(*content, words);
        }
        return !words.content.empty();
    }
    Done operator()(geo::Dimension& dimension) const {
        if (const auto* words = text(record, 1)) {
            dimension.text = *words;
        }
        if (const auto* name = text(record, 3)) {
            const auto* style = document.findDimensionStyle(*name);
            if (style == nullptr) {
                return false;
            }
            dimension.style = *style;
        }
        if (dimension.kind == geo::DimensionKind::Linear || dimension.kind == geo::DimensionKind::Aligned) {
            put(dimension.linePoint, place(record, 10));
            put(dimension.first, place(record, 13));
            put(dimension.second, place(record, 14));
            if (dimension.kind == geo::DimensionKind::Linear) {
                angle(dimension.rotation, 50);
            }
        }
        return true;
    }
    Done operator()(geo::Hatch& hatch) const {
        if (const auto* name = text(record, 2); name != nullptr && !model::sameName(*name, hatch.pattern.name)) {
            const auto* pattern = geo::findHatchPattern(*name);
            if (pattern == nullptr) {
                return false;
            }
            hatch.pattern = *pattern;
        }
        put(hatch.scale, number(record, 41));
        angle(hatch.rotation, 52);
        if (!(hatch.scale > 0.0)) {
            return false;
        }
        return loops(hatch);
    }
    Done loops(geo::Hatch& hatch) const {
        std::vector<geo::Polyline> out;
        constexpr int kPolyline = 2;
        const std::span groups{record};
        for (std::size_t i = 0; i < groups.size(); ++i) {
            if (groups[i].code != 92) {
                continue;
            }
            const auto kind = numberAt(groups[i]);
            if (!kind || (static_cast<int>(*kind) & kPolyline) == 0) {
                return std::unexpected{cannot(tl("A hatch made by a program has to have polylines as its boundaries."))};
            }
            const auto end = std::ranges::find_if(groups.subspan(i + 1), [](const auto& group) { return group.code == 92 || group.code == 97; });
            const auto from = groups.begin() + static_cast<std::ptrdiff_t>(i) + 1;
            auto vertices = verticesIn({from, end}, 0.0);
            if (vertices.size() < 2) {
                return false;
            }
            out.push_back(geo::Polyline{std::move(vertices), true});
        }
        if (!out.empty()) {
            hatch.loops = std::move(out);
        }
        return !hatch.loops.empty();
    }
    Done operator()(geo::Spline& spline) const {
        geo::Spline out;
        for (const auto& group : record) {
            const auto at = placeAt(group);
            const auto value = numberAt(group);
            if (group.code == 10 && at) {
                out.controls.push_back(*at);
            } else if (group.code == 11 && at) {
                out.fitPoints.push_back(*at);
            } else if (group.code == 40 && value) {
                out.knots.push_back(*value);
            } else if (group.code == 41 && value) {
                out.weights.push_back(*value);
            }
        }
        out.closed = (integer(record, 70).value_or(spline.closed ? 1 : 0) & 1) != 0;
        out.degree = integer(record, 71).value_or(spline.degree);
        if (out.controls.empty() && out.fitPoints.empty()) {
            return spline.isValid();
        }
        if (out.controls.empty()) {
            const auto through = geo::Spline::throughPoints(out.fitPoints, out.closed);
            spline = through.value_or(spline);
            return through.has_value();
        }
        if (!out.isValid()) {
            return false;
        }
        spline = std::move(out);
        return true;
    }
    Done operator()(geo::ConstructionLine& line) const {
        put(line.base, place(record, 10));
        if (const auto along = place(record, 11)) {
            if (along->length() < geo::kDefaultEps) {
                return false;
            }
            line.direction = along->normalized();
        }
        return true;
    }
    Done operator()(model::Insert& insert) const {
        if (const auto* name = text(record, 2); name != nullptr && !model::sameName(*name, insert.blockName())) {
            insert.block = document.findBlock(*name);
        }
        put(insert.position, place(record, 10));
        put(insert.scaleX, number(record, 41));
        put(insert.scaleY, number(record, 42));
        angle(insert.rotation, 50);
        if (integer(record, 70).value_or(0) > 1 || integer(record, 71).value_or(0) > 1) {
            return std::unexpected{cannot(tl("PongoCAD does not have inserts in rows and columns."))};
        }
        return insert.block != nullptr && insert.scaleX != 0.0 && insert.scaleY != 0.0;
    }
    /// Tables, leaders, pictures and so on: only the layer and the looks.
    template <typename Other>
    Done operator()(Other&) const { return true; }

    void angle(geo::Angle& out, int code) const {
        if (const auto value = number(record, code)) {
            out = geo::Angle::fromRadians(*value).normalizedTwoPi();
        }
    }
};

/// The geometry that a record of that kind begins with.
std::optional<model::EntityGeometry> emptyOf(const model::Document& document, const Record& record, const std::string& kind) {
    if (kind == "LINE") {
        return geo::LineSegment{};
    }
    if (kind == "CIRCLE") {
        return geo::Circle{};
    }
    if (kind == "ARC") {
        return geo::Arc{};
    }
    if (kind == "LWPOLYLINE") {
        return geo::Polyline{};
    }
    if (kind == "POINT") {
        return geo::Point{};
    }
    if (kind == "ELLIPSE") {
        return geo::Ellipse{};
    }
    if (kind == "SPLINE") {
        return geo::Spline{};
    }
    if (kind == "HATCH") {
        return geo::Hatch{};
    }
    if (kind == "XLINE" || kind == "RAY") {
        return geo::ConstructionLine{.ray = kind == "RAY"};
    }
    if (kind == "INSERT") {
        model::Insert out;
        if (const auto* name = text(record, 2)) {
            out.block = document.findBlock(*name);
        }
        return out;
    }
    if (kind == "TEXT" || kind == "MTEXT" || kind == "ATTDEF") {
        geo::Text out;
        out.style = document.currentTextStyle();
        out.annotation = {};
        if (kind == "MTEXT") {
            out.alignV = geo::TextAlignV::Top;
        } else if (kind == "ATTDEF") {
            out.attribute.emplace();
        }
        return out;
    }
    if (kind == "DIMENSION") {
        constexpr int kKind = 7;
        const int type = integer(record, 70).value_or(0) & kKind;
        if (type > 1) {
            return std::nullopt;
        }
        geo::Dimension out;
        out.kind = type == 0 ? geo::DimensionKind::Linear : geo::DimensionKind::Aligned;
        out.style = document.currentDimensionStyle();
        return out;
    }
    return std::nullopt;
}

/// Without these there is nothing to make.
bool hasNeeded(const Record& record, const std::string& kind) {
    const auto all = [&](std::initializer_list<int> codes) { return std::ranges::all_of(codes, [&](int code) { return lisp::groupOf(record, code) != nullptr; }); };
    if (kind == "LINE" || kind == "XLINE" || kind == "RAY") {
        return all({10, 11});
    }
    if (kind == "CIRCLE") {
        return all({10, 40});
    }
    if (kind == "ARC") {
        return all({10, 40, 50, 51});
    }
    if (kind == "TEXT" || kind == "MTEXT") {
        return all({1, 10}) && (kind == "MTEXT" || all({40}));
    }
    if (kind == "ELLIPSE") {
        return all({10, 11, 40});
    }
    if (kind == "INSERT") {
        return all({2, 10});
    }
    return kind != "HATCH" || all({2, 92});
}

/// A SOLID of three or four corners, the last two crosswise.
std::optional<geo::Hatch> solidFrom(const Record& record) {
    geo::Polyline outline{.closed = true};
    for (const int code : {10, 11, 13, 12}) {
        const auto at = place(record, code);
        if (at && (outline.vertices.empty() || !geo::areClose(outline.vertices.back().position, *at))) {
            outline.vertices.emplace_back(*at);
        }
    }
    constexpr std::size_t kLeast = 3;
    return outline.vertices.size() >= kLeast ? std::optional{geo::Hatch{.loops = {std::move(outline)}}} : std::nullopt;
}

template <typename Styles>
const typename Styles::value_type* named(const Styles& styles, const std::string& name) {
    const auto at = std::ranges::find_if(styles, [&](const auto& style) { return model::sameName(style.name, name); });
    return at != styles.end() ? &*at : nullptr;
}
template <typename Styles>
std::vector<std::string> namesOf(const Styles& styles) {
    std::vector<std::string> out;
    std::ranges::transform(styles, std::back_inserter(out), [](const auto& style) { return style.name; });
    return out;
}

} // namespace

const model::Layer* layerNamed(const model::Document& document, const std::string& name) noexcept {
    const auto* exact = document.findLayerByName(name);
    return exact != nullptr ? exact : named(document.layers(), name);
}

Record recordOf(const model::Document& document, const model::Entity& entity) {
    Record out;
    std::visit(Writer{document, entity, out}, entity.geometry);
    return out;
}

Done applyRecord(const model::Document& document, const Record& record, model::Entity& entity) {
    const auto looks = takeLooks(document, record, entity);
    return looks && *looks ? std::visit(Changer{document, record}, entity.geometry) : looks;
}

std::expected<std::optional<model::Entity>, std::string> objectFrom(const model::Document& document, const Record& record) {
    const auto* given = text(record, 0);
    if (given == nullptr) {
        return std::nullopt;
    }
    const auto kind = QString::fromStdString(*given).toUpper().toStdString();
    model::Entity out;
    out.layerId = document.activeLayerId();
    out.color = document.activeColor();
    out.linetype = document.lineSettings().linetype;
    out.lineweight = document.lineSettings().lineweight;
    out.space = integer(record, 67).value_or(document.currentSpace().isModel() ? 0 : 1) == 0 ? model::SpaceId::model() : document.currentSpace();
    if (kind == "SOLID" || kind == "TRACE") {
        const auto solid = solidFrom(record);
        const auto looks = solid ? takeLooks(document, record, out) : Done{false};
        if (!looks) {
            return std::unexpected{looks.error()};
        }
        if (!*looks) {
            return std::nullopt;
        }
        out.geometry = *solid;
        return out;
    }
    auto geometry = emptyOf(document, record, kind);
    if (!geometry) {
        return std::unexpected{cannot(tl("(entmake) cannot make objects of the kind %1 in PongoCAD.").arg(QString::fromStdString(kind)))};
    }
    if (!hasNeeded(record, kind)) {
        return std::nullopt;
    }
    out.geometry = std::move(*geometry);
    auto normal = record;
    if (auto* name = &std::get<std::string>(normal[static_cast<std::size_t>(lisp::groupOf(normal, 0) - normal.data())].value)) {
        *name = kind;
    }
    const auto good = applyRecord(document, normal, out);
    if (!good) {
        return std::unexpected{good.error()};
    }
    return *good ? std::optional{std::move(out)} : std::nullopt;
}

Record recordOf(const model::Document& document, const model::Layer& layer) {
    constexpr int kFrozen = 1;
    constexpr int kLocked = 4;
    Record out{{0, std::string{"LAYER"}}, {2, layer.name}, whole(70, (layer.frozen ? kFrozen : 0) + (layer.locked ? kLocked : 0))};
    const int index = dxf::nearestAci(layer.color);
    out.push_back(whole(62, layer.visible ? index : -index));
    if (!dxf::isAciColor(layer.color)) {
        out.push_back(whole(420, (layer.color.r << 16) + (layer.color.g << 8) + layer.color.b));
    }
    const auto* linetype = document.findLinetype(layer.linetype);
    out.push_back({6, linetype != nullptr ? linetype->name : std::string{"Continuous"}});
    out.push_back(whole(290, layer.printed ? 1 : 0));
    out.push_back(whole(370, layer.lineweight.hundredths));
    return out;
}

Done applyRecord(const model::Document& document, const Record& record, model::Layer& layer) {
    if (const auto flags = integer(record, 70)) {
        layer.frozen = (*flags & 1) != 0;
        layer.locked = (*flags & 4) != 0;
    }
    if (const auto index = integer(record, 62)) {
        constexpr int kLast = 255;
        if (*index == 0 || std::abs(*index) > kLast) {
            return false;
        }
        layer.visible = *index > 0;
        layer.color = dxf::aciToRgb(std::abs(*index));
    }
    if (integer(record, 420)) {
        layer.color = **colorIn(record);
    }
    if (const auto printed = integer(record, 290)) {
        layer.printed = *printed != 0;
    }
    if (const auto linetype = linetypeFrom(document, record, layer.linetype); !linetype || !*linetype || layer.linetype.isByLayer()) {
        return false;
    }
    return lineweightFrom(record, layer.lineweight) && !layer.lineweight.isByLayer();
}

Record attributeRecord(const model::Document& document, const model::Entity& entity, const std::string& tag) {
    Record out;
    const auto& words = std::get<geo::Text>(entity.geometry);
    Writer{document, entity, out}.line(words, "ATTRIB", dxf::textFromPlain(words.content));
    out.push_back({100, std::string{"AcDbAttribute"}});
    out.push_back({2, tag});
    out.push_back(whole(70, words.attribute && words.attribute->hidden ? 1 : 0));
    return out;
}

std::vector<std::string> tableNames(const model::Document& document, lisp::Table table) {
    switch (table) {
        case lisp::Table::Layers: return namesOf(document.layers());
        case lisp::Table::Linetypes: return namesOf(document.linetypes());
        case lisp::Table::TextStyles: return namesOf(document.textStyles().styles);
        case lisp::Table::DimensionStyles: return namesOf(document.dimensionStyles().styles);
        case lisp::Table::Views: return namesOf(document.namedViews());
        case lisp::Table::Blocks: {
            std::vector<std::string> out;
            std::ranges::transform(document.blocks(), std::back_inserter(out), [](const auto& block) { return block->name; });
            return out;
        }
        case lisp::Table::Other: break;
    }
    return {};
}

std::optional<Record> tableEntry(const model::Document& document, lisp::Table table, const std::string& name) {
    switch (table) {
        case lisp::Table::Layers: {
            const auto* layer = layerNamed(document, name);
            return layer != nullptr ? std::optional{recordOf(document, *layer)} : std::nullopt;
        }
        case lisp::Table::Linetypes: {
            const auto* linetype = document.findLinetypeByName(name);
            if (linetype == nullptr) {
                return std::nullopt;
            }
            const auto& dashes = linetype->pattern.dashes;
            double length = 0.0;
            std::ranges::for_each(dashes, [&](double dash) { length += std::abs(dash); });
            constexpr int kAlignment = 65;
            Record out{{0, std::string{"LTYPE"}}, {2, linetype->name}, whole(70, 0), {3, linetype->description}, whole(72, kAlignment),
                       whole(73, static_cast<int>(dashes.size())), {40, length}};
            std::ranges::for_each(dashes, [&](double dash) { out.push_back({49, dash}); });
            return out;
        }
        case lisp::Table::TextStyles: {
            const auto* style = document.findTextStyle(name);
            return style == nullptr ? std::nullopt : std::optional{Record{
                {0, std::string{"STYLE"}}, {2, style->name}, whole(70, 0), {40, style->fixedHeight}, {41, style->widthFactor}, {50, style->oblique.radians()},
                whole(71, 0), {42, document.currentTextStyle().fixedHeight}, {3, dxf::fontFileOf(style->font)}, {4, std::string{}}
            }};
        }
        case lisp::Table::DimensionStyles: {
            const auto* style = document.findDimensionStyle(name);
            return style == nullptr ? std::nullopt : std::optional{Record{
                {0, std::string{"DIMSTYLE"}}, {2, style->name}, whole(70, 0), {40, style->scale}, {41, style->arrowSize}, {42, style->extensionOffset},
                {43, style->baselineSpacing}, {44, style->extensionBeyond}, {140, style->textHeight}, {144, style->lengthFactor}, {147, style->textGap},
                whole(271, style->decimals)
            }};
        }
        case lisp::Table::Views: {
            const auto* view = named(document.namedViews(), name);
            return view == nullptr ? std::nullopt : std::optional{Record{{0, std::string{"VIEW"}}, {2, view->name}, whole(70, 0)}};
        }
        case lisp::Table::Blocks: {
            const auto block = document.findBlock(name);
            if (block == nullptr) {
                return std::nullopt;
            }
            constexpr int kHasAttributes = 2;
            Record out{{0, std::string{"BLOCK"}}, {2, block->name}, whole(70, model::attributesOf(*block).empty() ? 0 : kHasAttributes), {10, point(block->base)}};
            if (!block->entities.empty()) {
                const auto at = std::ranges::find(document.blocks(), block) - document.blocks().begin();
                out.push_back({-2, lisp::ObjectName{.id = 1, .where = lisp::ObjectName::kBlocks + static_cast<std::uint32_t>(at)}});
            }
            return out;
        }
        case lisp::Table::Other: break;
    }
    return std::nullopt;
}

} // namespace pongocad::ui
