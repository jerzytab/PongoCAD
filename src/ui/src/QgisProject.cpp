#include "QgisProject.hpp"

#include "Translated.hpp"
#include "ZipFile.hpp"

#include <pongocad/io/geo/MapService.hpp>
#include <pongocad/ui/MapServiceStore.hpp>
#include <pongocad/ui/MapStore.hpp>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrlQuery>
#include <QXmlStreamReader>

#include <algorithm>
#include <iterator>
#include <optional>
#include <utility>

namespace pongocad::ui {

namespace {

const QString kPacked = QStringLiteral("qgz");
const QString kPlain = QStringLiteral("qgs");

struct Place {
    QString id;
    bool visible;
};

/// "35,120,200,255" and, from QGIS 3.36, the same with more after it.
std::optional<core::geometry::Rgb> colorIn(const QString& text) {
    const auto parts = text.split(QLatin1Char{','});
    if (parts.size() < 3) {
        return std::nullopt;
    }
    const auto part = [&](qsizetype i) { return static_cast<std::uint8_t>(std::clamp(parts[i].toInt(), 0, 255)); };
    return core::geometry::Rgb{part(0), part(1), part(2)};
}

/// "EPSG:2178" as files of maps tell it.
std::string systemOf(const QString& name) {
    return name == QLatin1String{"EPSG:4326"} ? std::string{"OGC:CRS84"} : name.startsWith(QLatin1String{"EPSG:"}) ? name.toStdString() : std::string{};
}

/// "crs=EPSG:2180&layers=a&layers=b&styles=&styles=&url=https://..." as layers of their own; empty when it cannot be used.
std::vector<QgisLayer> servicesIn(const QString& source, const QgisLayer& like) {
    using Source = core::model::MapLayer::Source;
    const QUrlQuery query{source};
    const auto value = [&](const char* name) { return query.queryItemValue(QLatin1String{name}, QUrl::FullyDecoded); };
    const auto address = value("url");
    if (!MapServiceStore::troubleOf(address).isEmpty()) {
        return {};
    }
    auto one = like;
    one.system.clear();
    one.table.clear();
    if (value("type") == QLatin1String{"xyz"}) {
        one.source = Source::Tiles;
        one.file = address;
        one.table = io::geo::tileService(address.toStdString()).layers.front().name;
        return {one};
    }
    one.source = query.hasQueryItem(QStringLiteral("tileMatrixSet")) ? Source::Wmts : Source::Wms;
    one.file = QString::fromStdString(io::geo::bareAddress(address.toStdString()));
    const auto layers = query.allQueryItemValues(QStringLiteral("layers"), QUrl::FullyDecoded);
    const auto styles = query.allQueryItemValues(QStringLiteral("styles"), QUrl::FullyDecoded);
    std::vector<QgisLayer> out;
    for (qsizetype i = layers.size() - 1; i >= 0; --i) { // the first one is at the bottom there
        one.name = layers.size() > 1 ? QStringLiteral("%1 – %2").arg(like.name, layers[i]) : like.name;
        one.table = layers[i].toStdString();
        one.style = i < styles.size() ? styles[i].toStdString() : std::string{};
        out.push_back(one);
    }
    return out;
}

/// "pagingEnabled='true' srsname='EPSG:2180' typename='ms:dzialki' url='https://…'"; nullopt when it cannot be used.
std::optional<QgisLayer> objectServiceIn(const QString& source, const QgisLayer& like) {
    const auto value = [&](const QString& name) {
        const QRegularExpression pair{QStringLiteral("(?:^|\\s)%1='([^']*)'").arg(name), QRegularExpression::CaseInsensitiveOption};
        return pair.match(source).captured(1);
    };
    auto out = like;
    out.system.clear();
    out.source = core::model::MapLayer::Source::Wfs;
    out.file = QString::fromStdString(io::geo::bareAddress(value(QStringLiteral("url")).toStdString()));
    out.table = value(QStringLiteral("typename")).toStdString();
    return MapServiceStore::troubleOf(out.file).isEmpty() && !out.table.empty() ? std::optional{std::move(out)} : std::nullopt;
}

class Reader {
public:
    Reader(const QByteArray& text, QString folder) : xml_{text}, folder_{std::move(folder)} {}

    std::expected<QgisProject, QString> read() {
        if (!xml_.readNextStartElement() || xml_.name() != QLatin1String{"qgis"}) {
            return std::unexpected{tl("This is not a QGIS project.")};
        }
        while (xml_.readNextStartElement()) {
            if (xml_.name() == QLatin1String{"projectCrs"}) {
                out_.system = systemIn();
            } else if (xml_.name() == QLatin1String{"layer-tree-group"}) {
                group(true);
            } else if (xml_.name() == QLatin1String{"projectlayers"}) {
                while (xml_.readNextStartElement()) {
                    layer();
                }
            } else {
                xml_.skipCurrentElement();
            }
        }
        if (xml_.hasError()) {
            return std::unexpected{tl("This is not a QGIS project.")};
        }
        sort();
        return std::move(out_);
    }

private:
    struct Found {
        QString id;
        std::vector<QgisLayer> layers; ///< many of one service
    };

    /// The tree has the order, and what is switched off with the whole group.
    void group(bool visible) {
        while (xml_.readNextStartElement()) {
            const auto its = xml_.attributes();
            const bool shown = visible && its.value(QLatin1String{"checked"}) != QLatin1String{"Qt::Unchecked"};
            if (xml_.name() == QLatin1String{"layer-tree-group"}) {
                group(shown);
            } else {
                if (xml_.name() == QLatin1String{"layer-tree-layer"}) {
                    order_.push_back({its.value(QLatin1String{"id"}).toString(), shown});
                }
                xml_.skipCurrentElement();
            }
        }
    }

    std::string systemIn() {
        QString name;
        while (xml_.readNextStartElement()) {
            if (xml_.name() == QLatin1String{"spatialrefsys"}) {
                while (xml_.readNextStartElement()) {
                    if (xml_.name() == QLatin1String{"authid"}) {
                        name = xml_.readElementText();
                    } else {
                        xml_.skipCurrentElement();
                    }
                }
            } else {
                xml_.skipCurrentElement();
            }
        }
        return systemOf(name);
    }

    void layer() {
        QString id;
        QString source;
        QString provider;
        QgisLayer out;
        while (xml_.readNextStartElement()) {
            const auto name = xml_.name();
            if (name == QLatin1String{"id"}) {
                id = xml_.readElementText();
            } else if (name == QLatin1String{"datasource"}) {
                source = xml_.readElementText();
            } else if (name == QLatin1String{"layername"}) {
                out.name = xml_.readElementText();
            } else if (name == QLatin1String{"provider"}) {
                provider = xml_.readElementText();
            } else if (name == QLatin1String{"srs"}) {
                out.system = systemIn();
            } else if (name == QLatin1String{"renderer-v2"}) {
                out.color = color();
            } else {
                xml_.skipCurrentElement();
            }
        }
        const auto parts = source.split(QLatin1Char{'|'}); // the file, then what to take of it
        out.file = QDir::cleanPath(QDir{folder_}.absoluteFilePath(parts.front()));
        for (const auto& part : parts) {
            if (constexpr QLatin1String kTable{"layername="}; part.startsWith(kTable)) {
                out.table = part.sliced(kTable.size()).toStdString();
            }
        }
        if (provider == QLatin1String{"ogr"} && isMapFile(parts.front())) {
            found_.push_back({id, {std::move(out)}});
        } else if (auto services = provider == QLatin1String{"wms"} ? servicesIn(source, out) : std::vector<QgisLayer>{}; !services.empty()) {
            found_.push_back({id, std::move(services)});
        } else if (auto objects = provider == QLatin1String{"WFS"} ? objectServiceIn(source, out) : std::nullopt) {
            found_.push_back({id, {std::move(*objects)}});
        } else if (!out.name.isEmpty()) {
            out_.leftOut << out.name;
        }
    }

    /// The colour of the first symbol: of the line, or of the inside of an area or a point.
    std::optional<core::geometry::Rgb> color() {
        std::optional<core::geometry::Rgb> line;
        std::optional<core::geometry::Rgb> inside;
        int depth = 1;
        while (depth > 0 && !xml_.atEnd()) {
            const auto token = xml_.readNext();
            if (token == QXmlStreamReader::EndElement) {
                --depth;
            } else if (token == QXmlStreamReader::StartElement) {
                ++depth;
                const auto its = xml_.attributes();
                // Projects of QGIS before 3.26 have other words for the same.
                const auto key = its.hasAttribute(QLatin1String{"k"}) ? its.value(QLatin1String{"k"}) : its.value(QLatin1String{"name"});
                const auto value = its.hasAttribute(QLatin1String{"v"}) ? its.value(QLatin1String{"v"}) : its.value(QLatin1String{"value"});
                if (!line && key == QLatin1String{"line_color"}) {
                    line = colorIn(value.toString());
                } else if (!inside && key == QLatin1String{"color"}) {
                    inside = colorIn(value.toString());
                }
            }
        }
        return line ? line : inside;
    }

    void sort() {
        for (const auto& place : order_) {
            const auto at = std::ranges::find(found_, place.id, &Found::id);
            if (at != found_.end()) {
                for (auto& layer : at->layers) {
                    layer.visible = place.visible;
                    out_.layers.push_back(std::move(layer));
                }
                found_.erase(at);
            }
        }
        for (auto& rest : found_) {
            std::ranges::move(rest.layers, std::back_inserter(out_.layers));
        }
    }

    QXmlStreamReader xml_;
    QString folder_;
    QgisProject out_{};
    std::vector<Place> order_{};
    std::vector<Found> found_{};
};

} // namespace

bool isQgisProject(const QString& file) {
    const auto suffix = QFileInfo{file}.suffix().toLower();
    return suffix == kPacked || suffix == kPlain;
}

std::expected<QgisProject, QString> readQgisProject(const QString& path) {
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly)) {
        return std::unexpected{file.exists() ? file.errorString() : tl("The file is missing.")};
    }
    constexpr qint64 kLargest = 500'000'000;
    if (file.size() > kLargest) {
        return std::unexpected{tl("This is not a QGIS project.")};
    }
    auto text = file.readAll();
    if (QFileInfo{path}.suffix().compare(kPacked, Qt::CaseInsensitive) == 0) {
        text = unzipped(text, QLatin1Char{'.'} + kPlain, kLargest);
    }
    return Reader{text, QFileInfo{path}.absolutePath()}.read();
}

} // namespace pongocad::ui
