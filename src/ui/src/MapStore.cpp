#include <pongocad/ui/MapStore.hpp>

#include "Translated.hpp"

#include <pongocad/core/model/Units.hpp>
#include <pongocad/geodesy/CoordinateSystems.hpp>
#include <pongocad/io/geo/Gml.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace pongocad::ui {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

const QString kShape = QStringLiteral("shp");

bool isGeoPackage(const QString& file) {
    return QFileInfo{file}.suffix().compare(QLatin1String{"gpkg"}, Qt::CaseInsensitive) == 0;
}

bool isGml(const QString& file) {
    const auto suffix = QFileInfo{file}.suffix().toLower();
    return suffix == QLatin1String{"gml"} || suffix == QLatin1String{"xml"};
}

/// Kinds of objects in the Polish land register, whose names are those of its database; empty for others.
QString titleOfKind(std::string_view kind) {
    constexpr std::string_view kRegister{"EGB_"};
    if (!kind.starts_with(kRegister)) {
        return {};
    }
    kind.remove_prefix(kRegister.size());
    if (kind == "DzialkaEwidencyjna") {
        return tl("Plots");
    }
    if (kind == "Budynek") {
        return tl("Buildings");
    }
    if (kind == "BlokBudynku") {
        return tl("Parts of buildings");
    }
    if (kind == "ObiektTrwaleZwiazanyZBudynkiem") {
        return tl("Stairs, ramps and the like");
    }
    if (kind == "ObrebEwidencyjny") {
        return tl("Cadastral districts");
    }
    if (kind == "JednostkaEwidencyjna") {
        return tl("Cadastral units");
    }
    if (kind == "KonturUzytkuGruntowego") {
        return tl("Land uses");
    }
    if (kind == "KonturKlasyfikacyjny") {
        return tl("Soil classes");
    }
    return kind == "PunktGraniczny" ? tl("Boundary points") : QString{};
}

/// What GeoPackage has beside it while another program writes to it.
QString besideGeoPackage(const QString& file) {
    return file + QStringLiteral("-wal");
}

bool isShape(const QString& file) {
    return QFileInfo{file}.suffix().compare(kShape, Qt::CaseInsensitive) == 0;
}

/// The file beside the shapes with this ending, in letters of any size; empty when there is none.
QString besideShapes(const QString& file, const QString& suffix) {
    const QFileInfo info{file};
    const auto base = info.path() + QLatin1Char{'/'} + info.completeBaseName() + QLatin1Char{'.'};
    for (const auto& path : {base + suffix, base + suffix.toUpper()}) {
        if (QFileInfo::exists(path)) {
            return path;
        }
    }
    return {};
}

std::expected<QByteArray, QString> contentsOf(const QString& path) {
    QFile file{path};
    if (!file.exists()) {
        return std::unexpected{tl("The file is missing.")};
    }
    if (!file.open(QIODevice::ReadOnly)) {
        return std::unexpected{file.errorString()};
    }
    constexpr qint64 kLargest = 2'000'000'000;
    if (file.size() > kLargest) {
        return std::unexpected{tl("The file is larger than 2 GB.")};
    }
    auto read = file.readAll();
    if (read.size() != file.size()) {
        return std::unexpected{tl("The file could not be read to its end.")};
    }
    return read;
}

QByteArray besideContents(const QString& file, const char* suffix) {
    const auto path = besideShapes(file, QLatin1String{suffix});
    return path.isEmpty() ? QByteArray{} : contentsOf(path).value_or(QByteArray{});
}

std::string_view viewOf(const QByteArray& bytes) {
    return {bytes.constData(), static_cast<std::size_t>(bytes.size())};
}

/// `told`: the system, when the user knows it better than the file.
std::expected<io::geo::FeatureSet, QString> readFeatures(const QString& file, const std::string& table, const std::string& told, const io::geo::Area& area) {
    if (isGeoPackage(file)) {
        auto read = io::geo::readGeoPackage(toPath(file), table, area);
        return read ? std::expected<io::geo::FeatureSet, QString>{std::move(*read)} : std::unexpected{tl(read.error().c_str())};
    }
    const auto main = contentsOf(file);
    if (!main) {
        return std::unexpected{main.error()};
    }
    std::expected<io::geo::FeatureSet, std::string> read;
    if (isShape(file)) {
        const auto table = besideContents(file, "dbf");
        const auto system = besideContents(file, "prj");
        const auto letters = besideContents(file, "cpg");
        read = io::geo::readShapeFile({viewOf(*main), viewOf(table), viewOf(system), viewOf(letters)}, area);
    } else if (isGml(file)) {
        const auto northFirst = [&](const std::string& system, bool byStandard, const geo::Vec2& first) {
            return geodesy::isNorthFirst(told.empty() ? system : told, byStandard, first);
        };
        read = io::geo::readGml(viewOf(*main), table, northFirst, area);
    } else {
        read = io::geo::readGeoJson(viewOf(*main), area);
    }
    if (!read) {
        return std::unexpected{tl(read.error().c_str())};
    }
    return std::move(*read);
}

/// The area as the file has it. Its sides may be bent there, so points along them are taken too.
io::geo::Area areaInFile(const io::geo::Area& area, const geodesy::Conversion& way) {
    if (!area) {
        return std::nullopt;
    }
    geo::BoundingBox out;
    constexpr int kSteps = 8;
    for (int i = 0; i <= kSteps; ++i) {
        const double part = static_cast<double>(i) / kSteps;
        const geo::Vec2 along{area->min.x + (area->width() * part), area->min.y + (area->height() * part)};
        for (const auto& p : {geo::Vec2{along.x, area->min.y}, geo::Vec2{along.x, area->max.y}, geo::Vec2{area->min.x, along.y}, geo::Vec2{area->max.x, along.y}}) {
            if (const auto there = way.back(p)) {
                out.expandToInclude(*there);
            }
        }
    }
    return out.isValid() ? io::geo::Area{out} : std::nullopt;
}

/// Changes when the file does. Empty when it cannot be told, as in the middle of saving.
QString stampOf(const QString& file) {
    QStringList out;
    if (isGeoPackage(file)) { // it is touched even when it is only opened, but it has its own dates of changes
        const auto tables = io::geo::tablesOfGeoPackage(toPath(file));
        for (const auto& table : tables ? *tables : std::vector<io::geo::MapTable>{}) {
            out << QString::fromStdString(table.name + ' ' + table.changed);
        }
        return out.join(QLatin1Char{'|'});
    }
    if (!QFileInfo::exists(file)) {
        return {};
    }
    for (const auto& part : mapFileParts(file)) {
        const QFileInfo info{part};
        out << QStringLiteral("%1 %2 %3").arg(info.fileName()).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
    }
    return out.join(QLatin1Char{'|'});
}

} // namespace

MapSource::MapSource(const model::Document& document, const model::MapLayer& layer)
    : file{QString::fromStdString(layer.file)}, table{layer.table}, system{layer.system}, to{document.coordinateSystem().code}, area{document.mapContents().area} {
    const double metres = model::insertUnits()[static_cast<std::size_t>(document.units().insertUnit)].millimetres / 1000.0;
    metresPerUnit = metres > 0.0 ? metres : 1.0;
}

bool MapSource::operator==(const MapSource& other) const noexcept {
    const auto sameArea = [](const geo::BoundingBox& a, const geo::BoundingBox& b) {
        return a.min.distanceTo(b.min) <= 0.0 && a.max.distanceTo(b.max) <= 0.0;
    };
    return file == other.file && table == other.table && system == other.system && to == other.to && geo::isClose(metresPerUnit, other.metresPerUnit, 0.0)
        && area.has_value() == other.area.has_value() && (!area || sameArea(*area, *other.area));
}

bool isMapFile(const QString& file) {
    const auto suffix = QFileInfo{file}.suffix().toLower();
    return suffix == kShape || suffix == QLatin1String{"gpkg"} || isGml(file) || suffix == QLatin1String{"geojson"} || suffix == QLatin1String{"json"};
}

QString mapFilter() {
    return tl("Maps") + QStringLiteral(" (*.gpkg *.shp *.gml *.xml *.geojson *.json *.qgz *.qgs);;GeoPackage (*.gpkg);;Shapefile (*.shp);;GML (*.gml *.xml);;GeoJSON (*.geojson *.json);;")
         + tl("QGIS projects") + QStringLiteral(" (*.qgz *.qgs)");
}

QStringList mapFileParts(const QString& file) {
    QStringList out{file};
    if (isShape(file)) {
        for (const char* suffix : {"dbf", "shx", "prj", "cpg"}) {
            if (const auto path = besideShapes(file, QLatin1String{suffix}); !path.isEmpty()) {
                out << path;
            }
        }
    }
    if (const auto newest = besideGeoPackage(file); isGeoPackage(file) && QFileInfo::exists(newest)) {
        out << newest;
    }
    return out;
}

std::expected<std::vector<io::geo::MapTable>, QString> tablesOfMap(const QString& file) {
    if (isGml(file)) {
        const auto contents = contentsOf(file);
        if (!contents) {
            return std::unexpected{contents.error()};
        }
        auto kinds = io::geo::tablesOfGml(viewOf(*contents));
        if (!kinds) {
            return std::unexpected{tl(kinds.error().c_str())};
        }
        for (auto& kind : *kinds) {
            const auto title = titleOfKind(kind.name);
            kind.title = title.isEmpty() ? kind.name : title.toStdString();
        }
        return std::move(*kinds);
    }
    if (!isGeoPackage(file)) {
        return std::vector<io::geo::MapTable>(1);
    }
    auto read = io::geo::tablesOfGeoPackage(toPath(file));
    return read ? std::expected<std::vector<io::geo::MapTable>, QString>{std::move(*read)} : std::unexpected{tl(read.error().c_str())};
}

std::expected<std::string, QString> systemOfMap(const QString& file, const std::string& table) {
    if (isShape(file)) {
        if (!QFileInfo::exists(file)) {
            return std::unexpected{tl("The file is missing.")};
        }
        return besideContents(file, "prj").toStdString();
    }
    if (isGml(file)) {
        const auto contents = contentsOf(file);
        auto told = contents ? io::geo::systemOfGml(viewOf(*contents), table) : std::unexpected{contents.error().toStdString()};
        return told ? std::expected<std::string, QString>{std::move(*told)} : std::unexpected{tl(told.error().c_str())};
    }
    // An area that nothing is in: only what the file says about itself is wanted.
    const geo::BoundingBox nowhere{{1e300, 1e300}, {1.1e300, 1.1e300}};
    auto read = readFeatures(file, table, {}, nowhere);
    return read ? std::expected<std::string, QString>{std::move(read->system)} : std::unexpected{read.error()};
}

std::expected<MapPtr, QString> readMap(const MapSource& source) {
    auto system = source.system;
    if (system.empty()) {
        auto told = systemOfMap(source.file, source.table);
        if (!told) {
            return std::unexpected{told.error()};
        }
        system = std::move(*told);
    }
    if (source.to.empty()) {
        return std::unexpected{tl("Choose the coordinate system of the drawing first.")};
    }
    if (system.empty()) {
        return std::unexpected{tl("The file does not say in what coordinate system it is.")};
    }
    const auto way = geodesy::Conversion::fromFile(system, source.to, source.metresPerUnit);
    if (!way) {
        return std::unexpected{tl("There is no known way from the coordinate system of the file to that of the drawing.")};
    }
    auto read = readFeatures(source.file, source.table, source.system, areaInFile(source.area, *way));
    if (!read) {
        return std::unexpected{read.error()};
    }
    return std::make_shared<const io::geo::PlacedMap>(std::move(*read), [&](const geo::Vec2& p) { return (*way)(p); });
}

MapStore::MapStore(QObject* parent) : QObject{parent} {
    pool_.setMaxThreadCount(2); // two large files at once are enough for the memory
}

MapStore& MapStore::instance() {
    static QPointer<MapStore> store;
    if (!store) {
        store = new MapStore{QCoreApplication::instance()};
    }
    return *store;
}

void MapStore::dropOld() {
    constexpr std::chrono::minutes kKept{2};
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(entries_, [&](const Entry& entry) { return entry.reading.isDone() && now - entry.used > kKept; });
}

MapStore::Reading MapStore::map(const MapSource& source) {
    const auto now = std::chrono::steady_clock::now();
    if (const auto known = std::ranges::find(entries_, source, &Entry::source); known != entries_.end()) {
        known->used = now;
        return known->reading;
    }
    dropOld();
    entries_.push_back({source, {}, {}, ++next_, now});
    pool_.start([this, source, number = next_] {
        auto stamp = stampOf(source.file);
        auto read = readMap(source);
        QMetaObject::invokeMethod(this, [this, number, stamp = std::move(stamp), read = std::move(read)] {
            const auto at = std::ranges::find(entries_, number, &Entry::number);
            if (at == entries_.end()) {
                return;
            }
            at->used = std::chrono::steady_clock::now();
            at->stamp = stamp;
            if (read) {
                at->reading.map = *read;
            } else {
                at->reading.trouble = read.error();
            }
            emit loaded(QString{at->source.file});
        }, Qt::QueuedConnection);
    });
    return {};
}

MapStore::Reading MapStore::mapNow(const MapSource& source) {
    auto reading = map(source);
    if (!reading.isDone()) {
        waitForAll();
        reading = map(source);
    }
    return reading;
}

void MapStore::forget(const QString& file) {
    if (std::erase_if(entries_, [&](const Entry& entry) { return entry.source.file == file; }) > 0) {
        emit loaded(file);
    }
}

QStringList MapStore::changedFiles() const {
    QStringList out;
    for (const auto& entry : entries_) {
        if (!entry.reading.isDone() || out.contains(entry.source.file)) {
            continue;
        }
        if (const auto now = stampOf(entry.source.file); !now.isEmpty() && now != entry.stamp) {
            out << entry.source.file;
        }
    }
    return out;
}

void MapStore::keep(const QString& file) {
    const auto now = stampOf(file);
    for (auto& entry : entries_) {
        if (entry.source.file == file) {
            entry.stamp = now;
        }
    }
}

void MapStore::waitForAll() {
    do {
        pool_.waitForDone();
        QCoreApplication::sendPostedEvents(this);
    } while (pool_.activeThreadCount() > 0);
}

} // namespace pongocad::ui
