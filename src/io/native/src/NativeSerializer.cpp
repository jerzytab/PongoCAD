#include <opencad2d/io/native/NativeSerializer.hpp>

#include <opencad2d/core/geometry/Primitives.hpp>

#include <QByteArray>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QSaveFile>
#include <QString>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace opencad2d::io::native {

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
    if (c.byLayer) {
        return QStringLiteral("bylayer");
    }
    return QJsonObject{{"r", c.r}, {"g", c.g}, {"b", c.b}};
}

// Indexed by the enum values.
constexpr std::array kAlignH{"left", "center", "right"};
constexpr std::array kAlignV{"baseline", "bottom", "middle", "top"};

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
                QJsonArray vertices;
                for (const auto& v : g.vertices) {
                    vertices.append(QJsonObject{{"position", point(v.position)}, {"bulge", v.bulge}});
                }
                return {{"type", "polyline"}, {"closed", g.closed}, {"vertices", vertices}};
            } else if constexpr (std::is_same_v<T, geo::Point>) {
                return {{"type", "point"}, {"position", point(g.position)}};
            } else if constexpr (std::is_same_v<T, geo::Ellipse>) {
                return {
                    {"type", "ellipse"},
                    {"center", point(g.center)},
                    {"major_axis", point(g.majorAxis)},
                    {"ratio", g.ratio},
                    {"start_param_rad", g.startParam.radians()},
                    {"end_param_rad", g.endParam.radians()},
                };
            } else {
                static_assert(std::is_same_v<T, geo::Text>);
                return {
                    {"type", "text"},
                    {"position", point(g.position)},
                    {"height", g.height},
                    {"rotation_rad", g.rotation.radians()},
                    {"content", qstr(g.content)},
                    {"align_h", QLatin1String{kAlignH[static_cast<std::size_t>(g.alignH)]}},
                    {"align_v", QLatin1String{kAlignV[static_cast<std::size_t>(g.alignV)]}},
                };
            }
        },
        geometry
    );
}

QJsonObject entityObject(const model::Entity& entity) {
    QJsonObject object = geometryObject(entity.geometry);
    object.insert("id", idValue(entity.id.value));
    object.insert("layer", idValue(entity.layerId.value));
    object.insert("color", color(entity.color));
    return object;
}

QJsonObject layerObject(const model::Layer& layer) {
    return {
        {"id", idValue(layer.id.value)},
        {"name", qstr(layer.name)},
        {"color", color(layer.color)},
        {"visible", layer.visible},
        {"frozen", layer.frozen},
        {"locked", layer.locked},
    };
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
        return fail(QStringLiteral("%1: brak pola \"%2\"").arg(where, QLatin1String{key}));
    }
    return *it;
}

Result<double> number(const QJsonObject& object, const char* key, const QString& where) {
    auto value = field(object, key, where);
    if (!value) {
        return std::unexpected{value.error()};
    }
    if (!value->isDouble()) {
        return fail(QStringLiteral("%1: pole \"%2\" nie jest liczbą").arg(where, QLatin1String{key}));
    }
    return value->toDouble();
}

Result<std::uint64_t> id(const QJsonObject& object, const char* key, const QString& where) {
    auto value = number(object, key, where);
    if (!value) {
        return std::unexpected{value.error()};
    }
    if (*value < 1.0 || *value != static_cast<double>(static_cast<std::uint64_t>(*value))) {
        return fail(QStringLiteral("%1: niepoprawny identyfikator \"%2\"").arg(where, QLatin1String{key}));
    }
    return static_cast<std::uint64_t>(*value);
}

Result<bool> boolean(const QJsonObject& object, const char* key, const QString& where) {
    auto value = field(object, key, where);
    if (!value) {
        return std::unexpected{value.error()};
    }
    if (!value->isBool()) {
        return fail(QStringLiteral("%1: pole \"%2\" nie jest wartością logiczną").arg(where, QLatin1String{key}));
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
        return fail(QStringLiteral("%1: pole \"%2\" nie jest punktem [x, y]").arg(where, QLatin1String{key}));
    }
    return geo::Vec2{array[0].toDouble(), array[1].toDouble()};
}

Result<std::uint8_t> channel(const QJsonObject& object, const char* key, const QString& where) {
    auto value = number(object, key, where);
    if (!value) {
        return std::unexpected{value.error()};
    }
    if (*value < 0.0 || *value > 255.0) {
        return fail(QStringLiteral("%1: składowa koloru \"%2\" poza zakresem 0-255").arg(where, QLatin1String{key}));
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
    if (!value->isObject()) {
        return fail(QStringLiteral("%1: niepoprawny kolor").arg(where));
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

Result<model::Layer> readLayer(const QJsonObject& object, const QString& where) {
    auto layerId = id(object, "id", where);
    auto name = field(object, "name", where);
    auto layerColor = readColor(object, where);
    auto visible = boolean(object, "visible", where);
    auto frozen = boolean(object, "frozen", where);
    auto locked = boolean(object, "locked", where);
    if (!layerId) return std::unexpected{layerId.error()};
    if (!name) return std::unexpected{name.error()};
    if (!name->isString() || name->toString().isEmpty()) {
        return fail(QStringLiteral("%1: warstwa musi mieć nazwę").arg(where));
    }
    if (!layerColor) return std::unexpected{layerColor.error()};
    if (!visible) return std::unexpected{visible.error()};
    if (!frozen) return std::unexpected{frozen.error()};
    if (!locked) return std::unexpected{locked.error()};

    model::Layer layer;
    layer.id = model::LayerId{*layerId};
    layer.name = name->toString().toStdString();
    layer.color = *layerColor;
    layer.color.byLayer = false;
    layer.visible = *visible;
    layer.frozen = *frozen;
    layer.locked = *locked;
    return layer;
}

Result<geo::Polyline> readPolyline(const QJsonObject& object, const QString& where) {
    auto closed = boolean(object, "closed", where);
    auto vertices = field(object, "vertices", where);
    if (!closed) return std::unexpected{closed.error()};
    if (!vertices) return std::unexpected{vertices.error()};
    if (!vertices->isArray()) {
        return fail(QStringLiteral("%1: \"vertices\" nie jest listą").arg(where));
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
        polyline.vertices.emplace_back(*position, *bulge);
    }
    if (polyline.vertices.size() < 2) {
        return fail(QStringLiteral("%1: polilinia musi mieć co najmniej 2 wierzchołki").arg(where));
    }
    return polyline;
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
        return fail(QStringLiteral("%1: niepoprawne osie elipsy").arg(where));
    }
    return geo::Ellipse{*center, *major, *ratio, geo::Angle::fromRadians(*start), geo::Angle::fromRadians(*end)};
}

/// Position of a name in kAlignH / kAlignV.
template <std::size_t N>
Result<std::size_t> alignment(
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
    return fail(QStringLiteral("%1: nieznane wyrównanie \"%2\"").arg(where, name));
}

Result<geo::Text> readText(const QJsonObject& object, const QString& where) {
    auto position = readPoint(object, "position", where);
    auto height = number(object, "height", where);
    auto rotation = number(object, "rotation_rad", where);
    auto content = field(object, "content", where);
    auto alignH = alignment(object, "align_h", kAlignH, where);
    auto alignV = alignment(object, "align_v", kAlignV, where);
    if (!position) return std::unexpected{position.error()};
    if (!height) return std::unexpected{height.error()};
    if (!rotation) return std::unexpected{rotation.error()};
    if (!content) return std::unexpected{content.error()};
    if (!alignH) return std::unexpected{alignH.error()};
    if (!alignV) return std::unexpected{alignV.error()};
    if (*height <= 0.0) {
        return fail(QStringLiteral("%1: wysokość tekstu musi być dodatnia").arg(where));
    }
    if (!content->isString()) {
        return fail(QStringLiteral("%1: \"content\" nie jest tekstem").arg(where));
    }
    return geo::Text{
        *position, *height, geo::Angle::fromRadians(*rotation), content->toString().toStdString(),
        static_cast<geo::TextAlignH>(*alignH), static_cast<geo::TextAlignV>(*alignV)
    };
}

Result<model::EntityGeometry> readGeometry(const QJsonObject& object, const QString& where) {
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
    if (type == QStringLiteral("ellipse")) {
        auto ellipse = readEllipse(object, where);
        if (!ellipse) return std::unexpected{ellipse.error()};
        return *ellipse;
    }
    if (type == QStringLiteral("text")) {
        auto text = readText(object, where);
        if (!text) return std::unexpected{text.error()};
        return std::move(*text);
    }
    return fail(QStringLiteral("%1: nieznany typ obiektu \"%2\"").arg(where, type));
}

Result<model::Entity> readEntity(const QJsonObject& object, const QString& where) {
    auto entityId = id(object, "id", where);
    auto layerId = id(object, "layer", where);
    auto entityColor = readColor(object, where);
    auto geometry = readGeometry(object, where);
    if (!entityId) return std::unexpected{entityId.error()};
    if (!layerId) return std::unexpected{layerId.error()};
    if (!entityColor) return std::unexpected{entityColor.error()};
    if (!geometry) return std::unexpected{geometry.error()};

    model::Entity entity;
    entity.id = model::EntityId{*entityId};
    entity.layerId = model::LayerId{*layerId};
    entity.color = *entityColor;
    entity.geometry = std::move(*geometry);
    return entity;
}

Result<QJsonArray> array(const QJsonObject& object, const char* key) {
    auto value = field(object, key, QStringLiteral("plik"));
    if (!value) {
        return std::unexpected{value.error()};
    }
    if (!value->isArray()) {
        return fail(QStringLiteral("plik: \"%1\" nie jest listą").arg(QLatin1String{key}));
    }
    return value->toArray();
}

Result<model::Document> readDocument(const QJsonObject& root) {
    if (root.value(QStringLiteral("format")).toString() != qstr(kFormatName)) {
        return fail(QStringLiteral("To nie jest rysunek MicroCAD"));
    }
    auto version = number(root, "schema_version", QStringLiteral("plik"));
    if (!version) {
        return std::unexpected{version.error()};
    }
    if (*version > static_cast<double>(kCurrentSchemaVersion)) {
        return fail(QStringLiteral("Plik zapisano nowszą wersją MicroCAD (format %1, obsługiwany %2)")
                        .arg(*version)
                        .arg(kCurrentSchemaVersion));
    }

    auto layersJson = array(root, "layers");
    auto entitiesJson = array(root, "entities");
    if (!layersJson) return std::unexpected{layersJson.error()};
    if (!entitiesJson) return std::unexpected{entitiesJson.error()};

    std::vector<model::Layer> layers;
    for (qsizetype i = 0; i < layersJson->size(); ++i) {
        auto layer = readLayer((*layersJson)[i].toObject(), QStringLiteral("layers[%1]").arg(i));
        if (!layer) {
            return std::unexpected{layer.error()};
        }
        layers.push_back(std::move(*layer));
    }
    if (layers.empty()) {
        return fail(QStringLiteral("Rysunek musi mieć co najmniej jedną warstwę"));
    }
    const auto hasLayer = [&layers](std::uint64_t layerId) {
        return std::ranges::any_of(layers, [layerId](const model::Layer& l) { return l.id.value == layerId; });
    };

    std::vector<model::Entity> entities;
    entities.reserve(static_cast<std::size_t>(entitiesJson->size()));
    for (qsizetype i = 0; i < entitiesJson->size(); ++i) {
        const QString where = QStringLiteral("entities[%1]").arg(i);
        auto entity = readEntity((*entitiesJson)[i].toObject(), where);
        if (!entity) {
            return std::unexpected{entity.error()};
        }
        if (!hasLayer(entity->layerId.value)) {
            return fail(QStringLiteral("%1: warstwa %2 nie istnieje").arg(where).arg(entity->layerId.value));
        }
        if (!entities.empty() && entity->id.value <= entities.back().id.value) {
            return fail(QStringLiteral("%1: identyfikatory obiektów muszą rosnąć").arg(where));
        }
        entities.push_back(std::move(*entity));
    }

    auto activeLayer = id(root, "active_layer", QStringLiteral("plik"));
    auto activeColor = readColor(root.value(QStringLiteral("active")).toObject(), QStringLiteral("active"));
    if (!activeLayer) return std::unexpected{activeLayer.error()};
    if (!hasLayer(*activeLayer)) {
        return fail(QStringLiteral("plik: aktywna warstwa %1 nie istnieje").arg(*activeLayer));
    }
    if (!activeColor) return std::unexpected{activeColor.error()};

    model::Document document;
    document.setName(root.value(QStringLiteral("name")).toString().toStdString());
    document.setLayers(std::move(layers), model::LayerId{*activeLayer});
    document.restoreEntities(entities);
    document.setActiveColor(*activeColor);
    return document;
}

} // namespace

std::string serialize(const model::Document& document) {
    QJsonArray layers;
    for (const auto& layer : document.layers()) {
        layers.append(layerObject(layer));
    }
    QJsonArray entities;
    for (const auto& entity : document.entities()) {
        entities.append(entityObject(entity));
    }

    const QJsonObject root{
        {"format", qstr(kFormatName)},
        {"schema_version", static_cast<int>(kCurrentSchemaVersion)},
        {"name", qstr(document.name())},
        {"active_layer", idValue(document.activeLayerId().value)},
        {"active", QJsonObject{{"color", color(document.activeColor())}}},
        {"layers", layers},
        {"entities", entities},
    };
    return QJsonDocument{root}.toJson(QJsonDocument::Indented).toStdString();
}

std::expected<model::Document, NativeError> deserialize(std::string_view json) {
    QJsonParseError parseError{};
    const auto parsed = QJsonDocument::fromJson(
        QByteArray{json.data(), static_cast<qsizetype>(json.size())},
        &parseError
    );
    if (parseError.error != QJsonParseError::NoError) {
        return fail(QStringLiteral("Niepoprawny JSON (bajt %1): %2")
                        .arg(parseError.offset)
                        .arg(parseError.errorString()));
    }
    if (!parsed.isObject()) {
        return fail(QStringLiteral("To nie jest rysunek MicroCAD"));
    }
    return readDocument(parsed.object());
}

std::expected<void, NativeError> saveFile(const model::Document& document, const std::filesystem::path& filePath) {
    QSaveFile file{QString::fromStdU16String(filePath.u16string())};
    if (!file.open(QIODevice::WriteOnly)) {
        return fail(QStringLiteral("Nie można zapisać pliku: %1").arg(file.errorString()));
    }
    const std::string json = serialize(document);
    if (file.write(json.data(), static_cast<qint64>(json.size())) != static_cast<qint64>(json.size())) {
        file.cancelWriting();
        return fail(QStringLiteral("Błąd zapisu pliku: %1").arg(file.errorString()));
    }
    if (!file.commit()) {
        return fail(QStringLiteral("Nie można zapisać pliku: %1").arg(file.errorString()));
    }
    return {};
}

std::expected<model::Document, NativeError> loadFile(const std::filesystem::path& filePath) {
    QFile file{QString::fromStdU16String(filePath.u16string())};
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("Nie można otworzyć pliku: %1").arg(file.errorString()));
    }
    const QByteArray content = file.readAll();
    return deserialize(std::string_view{content.constData(), static_cast<std::size_t>(content.size())});
}

} // namespace opencad2d::io::native
