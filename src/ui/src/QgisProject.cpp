#include "QgisProject.hpp"

#include "Translated.hpp"
#include "ZipFile.hpp"

#include <pongocad/ui/MapStore.hpp>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QXmlStreamReader>

#include <algorithm>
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
        QgisLayer layer;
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
            found_.push_back({id, std::move(out)});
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
                at->layer.visible = place.visible;
                out_.layers.push_back(std::move(at->layer));
                found_.erase(at);
            }
        }
        for (auto& rest : found_) {
            out_.layers.push_back(std::move(rest.layer));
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
