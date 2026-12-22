#include <microcad/automation/ScriptDocument.hpp>

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Measure.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <optional>
#include <utility>
#include <variant>

namespace microcad::automation {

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
        refuse(QStringLiteral("„%1” ma być liczbą").arg(name));
    }
    return read;
}

double positive(const QJsonValue& value, const QString& name) {
    const double read = number(value, name);
    if (read <= geo::kDefaultEps) {
        refuse(QStringLiteral("„%1” ma być większe od zera").arg(name));
    }
    return read;
}

geo::Vec2 point(const QJsonValue& value, const QString& name) {
    const auto pair = value.toArray();
    if (pair.size() != 2) {
        refuse(QStringLiteral("„%1” ma być punktem (x, y)").arg(name));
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

/// "#rrggbb"; null is "JakWarstwa".
model::ColorRgb color(const QJsonValue& value) {
    if (value.isNull()) {
        return model::ColorRgb::fromByLayer();
    }
    const QString read = value.toString();
    bool ok = false;
    const uint rgb = read.size() == 7 && read.startsWith(QLatin1Char('#')) ? read.mid(1).toUInt(&ok, 16) : 0;
    if (!ok) {
        refuse(QStringLiteral("Nieznany kolor: %1").arg(read));
    }
    return {static_cast<std::uint8_t>(rgb >> 16U), static_cast<std::uint8_t>((rgb >> 8U) & 0xffU), static_cast<std::uint8_t>(rgb & 0xffU)};
}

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
    QString operator()(const geo::Table&) const { return QStringLiteral("table"); }
    QString operator()(const geo::Hatch&) const { return QStringLiteral("hatch"); }
    QString operator()(const geo::Spline&) const { return QStringLiteral("spline"); }
    QString operator()(const geo::Region&) const { return QStringLiteral("region"); }
    QString operator()(const geo::ConstructionLine&) const { return QStringLiteral("construction_line"); }
    QString operator()(const model::Insert&) const { return QStringLiteral("insert"); }
    QString operator()(const model::SheetView&) const { return QStringLiteral("sheet_view"); }
};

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
    }
    return out;
}

/// The geometry with the values of `set`; what it does not name stays.
model::EntityGeometry withFields(model::EntityGeometry geometry, const QJsonObject& set) {
    const auto known = fields(geometry);
    for (const QString& key : set.keys()) {
        if (!known.contains(key)) {
            refuse(QStringLiteral("Obiekt „%1” nie ma właściwości „%2”, którą można ustawić").arg(std::visit(TypeName{}, geometry), key));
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
            refuse(QStringLiteral("Linia ma zerową długość"));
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
                vertices.emplace_back(
                    point(vertex, QStringLiteral("points")), index < polyline->vertices.size() ? polyline->vertices[index].bulge : 0.0
                );
            }
            polyline->vertices = std::move(vertices);
        }
        const auto bulges = set.value(QStringLiteral("bulges")).toArray();
        if (static_cast<std::size_t>(bulges.size()) > polyline->vertices.size()) {
            refuse(QStringLiteral("„bulges” ma więcej wartości niż jest punktów"));
        }
        for (qsizetype i = 0; i < bulges.size(); ++i) {
            polyline->vertices[static_cast<std::size_t>(i)].bulge = number(bulges[i], QStringLiteral("bulges"));
        }
        polyline->closed = set.value(QStringLiteral("closed")).toBool(polyline->closed);
        if (polyline->vertices.size() < 2) {
            refuse(QStringLiteral("Polilinia potrzebuje co najmniej dwóch punktów"));
        }
    } else if (auto* at = std::get_if<geo::Point>(&geometry)) {
        with("position", point, at->position);
    } else if (auto* ellipse = std::get_if<geo::Ellipse>(&geometry)) {
        with("center", point, ellipse->center);
        with("major_axis", point, ellipse->majorAxis);
        with("ratio", positive, ellipse->ratio);
        if (geo::isZero(ellipse->majorAxis.length())) {
            refuse(QStringLiteral("Elipsa ma zerową oś"));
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
            refuse(QStringLiteral("Tekst jest pusty"));
        }
    }
    return geometry;
}

/// Nothing is left out, so that a new object is what the script said.
model::EntityGeometry newGeometry(const QString& type, const model::Document& document) {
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
        return made;
    }
    refuse(QStringLiteral("Skrypt nie może jeszcze dodać obiektu „%1”").arg(type));
}

} // namespace

ScriptDocument::ScriptDocument(const model::Document& drawing, std::string description)
    : work_{drawing}
    , changes_{std::make_unique<core::commands::CompositeCommand>(std::move(description))}
    , firstNew_{drawing.entities().empty() ? 0 : drawing.entities().back().id.value + 1} {}

ScriptDocument::Answer ScriptDocument::call(const QString& method, const QJsonObject& params) {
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
    } catch (const BadRequest& bad) {
        return std::unexpected{bad.message};
    }
    return std::unexpected{QStringLiteral("Nieznane żądanie: %1").arg(method)};
}

std::unique_ptr<core::commands::Command> ScriptDocument::takeChanges() {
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
        out.push_back(&*it);
    }
    return out;
}

void ScriptDocument::apply(std::unique_ptr<core::commands::Command> command) {
    closeAdded();
    command->execute(work_);
    changes_->add(std::move(command));
}

void ScriptDocument::closeAdded() {
    if (!added_.empty()) {
        changes_->add(std::make_unique<AddEntitiesCommand>(std::exchange(added_, {})));
    }
}

QJsonArray ScriptDocument::addAll(std::vector<AddEntitiesCommand::NewEntitySpec> specs) {
    AddEntitiesCommand command{std::move(specs)};
    command.execute(work_);
    QJsonArray ids;
    for (const auto& entity : command.createdEntities()) {
        ids.append(static_cast<qint64>(entity.id.value));
        added_.push_back(entity);
    }
    return ids;
}

std::expected<model::LayerId, QString> ScriptDocument::layerNamed(const QJsonValue& name) const {
    const QString wanted = name.toString();
    if (const auto* layer = work_.findLayerByName(wanted.toStdString())) {
        return layer->id;
    }
    return std::unexpected{QStringLiteral("Nie ma warstwy „%1”").arg(wanted)};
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
        out.append(object);
    }
    return out;
}

ScriptDocument::Answer ScriptDocument::add(const QJsonObject& params) {
    std::vector<AddEntitiesCommand::NewEntitySpec> specs;
    for (const auto& value : params.value(QStringLiteral("objects")).toArray()) {
        auto object = value.toObject();
        auto spec = AddEntitiesCommand::NewEntitySpec{newGeometry(object.take(QStringLiteral("type")).toString(), work_)};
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
        spec.geometry = withFields(std::move(spec.geometry), object);
        specs.push_back(std::move(spec));
    }
    if (specs.empty()) {
        return QJsonArray{};
    }
    return addAll(std::move(specs));
}

std::expected<std::vector<model::Entity>, QString> ScriptDocument::changeable(const QJsonObject& params) const {
    std::vector<model::Entity> out;
    for (const auto& id : params.value(QStringLiteral("ids")).toArray()) {
        const auto* entity = work_.findEntity(model::EntityId{static_cast<std::uint64_t>(id.toInteger())});
        if (entity == nullptr) {
            return std::unexpected{QStringLiteral("Tego obiektu nie ma już w rysunku (id %1)").arg(id.toInteger())};
        }
        if (const auto* layer = work_.findLayer(entity->layerId); layer != nullptr && layer->locked) {
            return std::unexpected{QStringLiteral("Warstwa „%1” jest zablokowana").arg(text(layer->name))};
        }
        out.push_back(*entity);
    }
    // One twice would be changed twice.
    std::ranges::sort(out, {}, &model::Entity::id);
    const auto repeated = std::ranges::unique(out, {}, &model::Entity::id);
    out.erase(repeated.begin(), repeated.end());
    return out;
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
        entity.geometry = withFields(std::move(entity.geometry), set);
    }
    if (!after.empty()) {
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
            return std::unexpected{QStringLiteral("Oś odbicia ma zerową długość")};
        }
        change = [a, b](const auto& g) { return model::mirrorGeometry(g, a, b); };
    } else {
        return std::unexpected{QStringLiteral("Nieznane przekształcenie: %1").arg(kind)};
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
    }
    apply(std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(*before), std::move(after)));
    return ids;
}

ScriptDocument::Answer ScriptDocument::measure(const QJsonObject& params) const {
    const auto* entity = work_.findEntity(model::EntityId{static_cast<std::uint64_t>(params.value(QStringLiteral("id")).toInteger())});
    if (entity == nullptr) {
        return std::unexpected{QStringLiteral("Tego obiektu nie ma już w rysunku")};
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
            {QStringLiteral("current"), layer.id == work_.activeLayerId()},
        });
    }
    return out;
}

ScriptDocument::Answer ScriptDocument::setLayer(const QJsonObject& params) {
    const std::string name = params.value(QStringLiteral("name")).toString().trimmed().toStdString();
    if (name.empty()) {
        return std::unexpected{QStringLiteral("Warstwa musi mieć nazwę")};
    }
    auto table = work_.layers();
    const auto* known = work_.findLayerByName(name);
    const auto id = known != nullptr ? known->id : model::LayerId{std::ranges::max(table, {}, &model::Layer::id).id.value + 1};
    if (known == nullptr) {
        if (!params.value(QStringLiteral("create")).toBool()) {
            return std::unexpected{QStringLiteral("Nie ma warstwy „%1”").arg(text(name))};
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
    const auto active = set.value(QStringLiteral("current")).toBool() ? id : work_.activeLayerId();
    if (layer.frozen && active == id) {
        return std::unexpected{QStringLiteral("Warstwa bieżąca nie może być zamrożona")};
    }
    if (table != work_.layers() || active != work_.activeLayerId()) {
        apply(std::make_unique<core::commands::SetLayersCommand>(work_.layers(), work_.activeLayerId(), std::move(table), active));
    }
    return QJsonValue{};
}

} // namespace microcad::automation
