// MainWindow: the map on which the drawing lies, and files of maps under it.

#include <pongocad/ui/MainWindow.hpp>

#include "MainWindowShared.hpp"
#include "MapChoiceDialog.hpp"
#include "MapServiceDialog.hpp"
#include "PlotSearchDialog.hpp"
#include "QgisProject.hpp"
#include "Translated.hpp"

#include <pongocad/core/commands/DataCommands.hpp>
#include <pongocad/core/commands/MapConversion.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/geodesy/CoordinateSystems.hpp>
#include <pongocad/io/geo/MapExport.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/CoordinateSystemDialog.hpp>
#include <pongocad/ui/MapPanel.hpp>
#include <pongocad/ui/MapObjectStore.hpp>
#include <pongocad/ui/MapServiceStore.hpp>

#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSaveFile>
#include <QTimer>

#include <algorithm>
#include <array>
#include <expected>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace pongocad::ui {

namespace commands = core::commands;
namespace model = core::model;

namespace {

constexpr int kMetres = 6; ///< among insertUnits()

/// Seen on a dark and on a white ground, and unlike one another.
constexpr std::array<core::geometry::Rgb, 6> kLayerColors{{{0, 150, 136}, {200, 120, 40}, {90, 130, 220}, {180, 80, 160}, {110, 150, 50}, {200, 80, 80}}};

/// Not taken by another layer, and good for a layer of the drawing and a data set too.
std::string freeName(const QString& wanted, const std::vector<model::MapLayer>& layers) {
    auto base = wanted.simplified();
    for (const QChar bad : QStringLiteral("<>/\\\":;?*|=,`")) {
        base.replace(bad, QLatin1Char{'_'});
    }
    if (!model::isValidDataName(base.toStdString())) {
        base = tl("Map");
    }
    auto out = base.toStdString();
    for (int next = 2; std::ranges::contains(layers, out, &model::MapLayer::name); ++next) {
        out = QStringLiteral("%1 (%2)").arg(base).arg(next).toStdString();
    }
    return out;
}

/// A layer that is to be added.
struct MapToAdd {
    QString name;
    QString file;
    std::string table{};
    std::string system{}; ///< when the project tells it
    std::optional<core::geometry::Rgb> color{};
    bool visible{true};
    model::MapLayer::Source source{model::MapLayer::Source::File};
    std::string style{};
};

/// The user chooses when there are many. `proposed` gets the system of a project, `troubles` what cannot be added.
std::vector<MapToAdd> mapsIn(const QString& file, QWidget* parent, std::string& proposed, QStringList& troubles) {
    const auto fileName = QFileInfo{file}.fileName();
    std::vector<MapToAdd> all;
    if (isQgisProject(file)) {
        auto project = readQgisProject(file);
        if (!project) {
            troubles << QStringLiteral("%1: %2").arg(fileName, project.error());
            return {};
        }
        for (auto& layer : project->layers) {
            all.push_back({layer.name, layer.file, std::move(layer.table), std::move(layer.system), layer.color, layer.visible, layer.source, std::move(layer.style)});
        }
        if (proposed.empty()) {
            proposed = project->system;
        }
        if (!project->leftOut.isEmpty()) {
            troubles << tl("Layers of kinds that cannot be read here (images, databases, some services): %1").arg(project->leftOut.join(QStringLiteral(", ")));
        }
    } else {
        const auto tables = tablesOfMap(file);
        if (!tables) {
            troubles << QStringLiteral("%1: %2").arg(fileName, tables.error());
            return {};
        }
        for (const auto& table : *tables) {
            all.push_back({tables->size() > 1 ? QString::fromStdString(table.title) : QFileInfo{file}.completeBaseName(), file, table.name});
        }
    }
    if (all.empty()) {
        troubles << QStringLiteral("%1: %2").arg(fileName, tl("There are no layers with objects in this file."));
    }
    if (all.size() < 2) {
        return all;
    }
    QStringList names;
    std::ranges::transform(all, std::back_inserter(names), &MapToAdd::name);
    MapChoiceDialog dialog{fileName, names, parent};
    std::vector<MapToAdd> out;
    if (dialog.exec() == QDialog::Accepted) {
        std::ranges::transform(dialog.chosen(), std::back_inserter(out), [&](std::size_t i) { return all[i]; });
    }
    return out;
}

io::geo::ExportNames exportNames() {
    const auto word = [](const QString& text) { return text.toLower().toStdString(); };
    return {word(tl("Layer")), word(tl("Text")), word(tl("Height")), word(tl("Rotation")), word(tl("Block")), word(tl("Points")), word(tl("Lines")), word(tl("Areas"))};
}

struct OutFile {
    QString path;
    std::string contents;
};

std::expected<std::vector<OutFile>, QString> shapeFiles(const QString& file, const std::vector<io::geo::MapSheet>& sheets, const io::geo::SystemText& system) {
    std::vector<OutFile> out;
    const QFileInfo info{file};
    const auto base = info.path() + QLatin1Char{'/'} + info.completeBaseName();
    std::vector<model::MapLayer> names; // only for telling them apart
    for (const auto& sheet : sheets) {
        auto parts = io::geo::shapeFileOf(sheet, system);
        if (!parts) {
            return std::unexpected{tl(parts.error().c_str())};
        }
        names.push_back({.name = freeName(QString::fromStdString(sheet.name).toLower(), names)});
        const auto name = sheets.size() == 1 ? base : base + QLatin1Char{'_'} + QString::fromStdString(names.back().name);
        for (auto& part : *parts) {
            out.push_back({name + QLatin1Char{'.'} + QString::fromStdString(part.ending), std::move(part.contents)});
        }
    }
    return out;
}

std::expected<void, QString> save(const std::vector<OutFile>& files) {
    for (const auto& one : files) {
        QSaveFile file{one.path};
        const auto size = static_cast<qint64>(one.contents.size());
        if (!file.open(QIODevice::WriteOnly) || file.write(one.contents.data(), size) != size || !file.commit()) {
            return std::unexpected{tl("The file cannot be saved: %1").arg(file.errorString())};
        }
    }
    return {};
}

/// The same objects as those of the map, with a layer and a data set of its name.
std::shared_ptr<const model::Document> drawnFrom(const std::vector<FoundFeature>& features, const std::vector<model::MapLayer>& layers) {
    auto out = std::make_shared<model::Document>();
    std::map<std::string, model::LayerId> ids;
    std::vector<model::DataSet> sets;
    for (const auto& one : features) {
        const auto& fields = one.map->fields();
        auto layer = ids.find(one.layer);
        if (layer == ids.end()) {
            const auto known = std::ranges::find(layers, one.layer, &model::MapLayer::name);
            const auto rgb = known != layers.end() ? known->color : core::geometry::Rgb{};
            const auto name = freeName(QString::fromStdString(one.layer), {});
            layer = ids.emplace(one.layer, out->addLayer(name, model::ColorRgb{rgb.r, rgb.g, rgb.b})).first;
            if (!fields.empty()) {
                sets.push_back({one.layer, fields});
            }
        }
        const auto& feature = one.map->features()[one.index];
        model::ObjectData data;
        if (!fields.empty()) {
            auto& values = data.sets[one.layer];
            for (std::size_t i = 0; i < fields.size() && i < feature.values.size(); ++i) {
                if (!feature.values[i].empty()) {
                    values.insert_or_assign(fields[i].name, feature.values[i]);
                }
            }
        }
        const auto told = data.sets.empty() ? nullptr : std::make_shared<const model::ObjectData>(std::move(data));
        for (auto& geometry : io::geo::objectsOf(feature)) {
            const auto id = out->addEntity(std::move(geometry), layer->second);
            if (const auto* added = out->findEntity(id); added != nullptr && told != nullptr) {
                auto entity = *added;
                entity.data = told;
                out->updateEntity(entity);
            }
        }
    }
    out->setDataSets(std::move(sets));
    return out;
}

core::geometry::BoundingBox boxOf(const model::ViewArea& area) {
    core::geometry::BoundingBox out;
    const auto along = core::geometry::Vec2::fromPolar(area.width / 2.0, area.level);
    const auto up = core::geometry::Vec2::fromPolar(area.height / 2.0, area.level).perpCcw();
    for (const auto& corner : {along + up, along - up, -along + up, -along - up}) {
        out.expandToInclude(area.center + corner);
    }
    return out;
}

/// A box in degrees, in the drawing.
core::geometry::BoundingBox boxOnMap(const core::geometry::BoundingBox& degrees, const model::Document& document) {
    core::geometry::BoundingBox out;
    const auto way = geodesy::Conversion::fromFile("OGC:CRS84", document.coordinateSystem().code, MapSource{document, {}}.metresPerUnit);
    constexpr int kSteps = 10;
    for (int i = 0; way && i <= kSteps; ++i) {
        for (int k = 0; k <= kSteps; ++k) {
            const auto at = (*way)({degrees.min.x + degrees.width() * i / kSteps, degrees.min.y + degrees.height() * k / kSteps});
            if (at && geodesy::isUsedAt(document.coordinateSystem().code, MapSource{document, {}}.metresPerUnit, *at)) {
                out.expandToInclude(*at); // a map of the whole world would be shown from the moon
            }
        }
    }
    return out;
}

} // namespace

void MainWindow::registerMapCommands() {
    commandHandlers_.insert_or_assign("MAPSYSTEM", [this] { chooseCoordinateSystem(); });
    commandHandlers_.insert_or_assign("MAPCONVERT", [this] { convertToOtherMap(); });
    commandHandlers_.insert_or_assign("MAP", [this] { toggleMap(); });
    commandHandlers_.insert_or_assign("MAPADD", [this] { askForMaps(); });
    commandHandlers_.insert_or_assign("MAPSERVICE", [this] { askForMapService(); });
    commandHandlers_.insert_or_assign("MAPPLOT", [this] { askForPlot(); });
    commandHandlers_.insert_or_assign("MAPAREA", [this] { askForMapArea(); });
    commandHandlers_.insert_or_assign("MAPZOOM", [this] { zoomToMap(); });
    commandHandlers_.insert_or_assign("MAPIDENTIFY", [this] { identifyOnMap(); });
    commandHandlers_.insert_or_assign("MAPTAKE", [this] { takeFromMap(); });
    commandHandlers_.insert_or_assign("MAPEXPORT", [this] { askForMapExport(); });
    commandHandlers_.insert_or_assign("MAPFIELDS", [this] { takeFieldsOfMap(); });
}

QMenu* MainWindow::addMapMenu(QMenuBar* bar) {
    auto* menu = bar->addMenu(tl("&Map"));
    addMenuItem(menu, tl("Map &Panel"), QStringLiteral("MAP"), CadIconId::MapLayers);
    addMenuItem(menu, tl("&Add Map Files..."), QStringLiteral("MAPADD"), CadIconId::MapAdd);
    addMenuItem(menu, tl("Add a Map from the I&nternet..."), QStringLiteral("MAPSERVICE"), CadIconId::MapService);
    addMenuItem(menu, tl("&Find a Plot..."), QStringLiteral("MAPPLOT"), CadIconId::MapPlot);
    addMenuItem(menu, tl("Project A&rea"), QStringLiteral("MAPAREA"), CadIconId::MapArea);
    addMenuItem(menu, tl("&Zoom to Layer"), QStringLiteral("MAPZOOM"), CadIconId::ZoomExtents);
    menu->addSeparator();
    addMenuItem(menu, tl("&Identify Objects"), QStringLiteral("MAPIDENTIFY"), CadIconId::MapIdentify);
    addMenuItem(menu, tl("&Take into the Drawing"), QStringLiteral("MAPTAKE"), CadIconId::MapTake);
    addMenuItem(menu, tl("&Export to a Map File..."), QStringLiteral("MAPEXPORT"), CadIconId::MapExport);
    addMenuItem(menu, tl("&Fields as a Data Set"), QStringLiteral("MAPFIELDS"), CadIconId::MapFields);
    menu->addSeparator();
    addMenuItem(menu, tl("&Coordinate System..."), QStringLiteral("MAPSYSTEM"), CadIconId::MapSystem);
    addMenuItem(menu, tl("Con&vert to Another System..."), QStringLiteral("MAPCONVERT"), CadIconId::MapConvert);
    return menu;
}

std::optional<core::geometry::Vec2> MainWindow::middleOfModel() const {
    const auto extents = document_.computeExtents(model::SpaceId{});
    return extents.isValid() ? std::optional{extents.center()} : std::nullopt;
}

std::unique_ptr<commands::Command> MainWindow::systemChange(const model::CoordinateSystem& system, int unit) const {
    auto units = document_.units();
    units.insertUnit = unit;
    auto change = std::make_unique<commands::CompositeCommand>("MAPSYSTEM");
    change->add(std::make_unique<commands::SetUnitsCommand>(units));
    change->add(std::make_unique<commands::SetCoordinateSystemCommand>(system));
    return change;
}

void MainWindow::chooseCoordinateSystem() {
    if (!isWholeDrawingShown()) {
        return;
    }
    const auto& now = document_.coordinateSystem();
    // Maps are drawn in metres, though a new drawing says millimetres before anybody has thought of it.
    const int unit = now.isSet() || document_.units() != model::DrawingUnits{} ? document_.units().insertUnit : kMetres;
    CoordinateSystemDialog dialog{CoordinateSystemDialog::Purpose::Tell, now, unit, middleOfModel(), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto chosen = dialog.system();
    const int chosenUnit = chosen.isSet() ? dialog.unit() : document_.units().insertUnit;
    if (chosen == now && chosenUnit == document_.units().insertUnit) {
        return;
    }
    undoStack_.executeAndPush(systemChange(chosen, chosenUnit), document_);
    appendHistory(tl("MAPSYSTEM Coordinate system: %1").arg(chosen.isSet() ? coordinateSystemName(chosen) : tl("none")));
}

void MainWindow::convertToOtherMap() {
    if (!isWholeDrawingShown()) {
        return;
    }
    if (!document_.coordinateSystem().isSet()) {
        appendHistory(tl("MAPCONVERT First choose the coordinate system in which the drawing is now."));
        chooseCoordinateSystem();
        if (!document_.coordinateSystem().isSet()) {
            return;
        }
    }
    CoordinateSystemDialog dialog{CoordinateSystemDialog::Purpose::Convert, document_.coordinateSystem(), document_.units().insertUnit, middleOfModel(), this};
    if (dialog.exec() == QDialog::Accepted) {
        convertTo(dialog.system());
    }
}

void MainWindow::convertTo(const model::CoordinateSystem& system) {
    canvasWidget_->finishTextEditing();
    const auto refuse = [&](const QString& why) { QMessageBox::warning(this, tl("Convert to Another Coordinate System"), why); };
    const double metres = model::insertUnits()[static_cast<std::size_t>(document_.units().insertUnit)].millimetres / 1000.0;
    if (metres <= 0.0) {
        refuse(tl("The drawing has no unit. Choose one in the window of the coordinate system."));
        return;
    }
    const auto from = document_.coordinateSystem();
    const auto way = geodesy::Conversion::between(from.code, system.code, metres);
    if (!way) {
        refuse(tl("There is no known way between these two systems."));
        return;
    }
    const bool tied = !document_.ties().empty();
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    auto change = commands::convertToMap(document_, system, [&](const core::geometry::Vec2& p) { return (*way)(p); });
    QGuiApplication::restoreOverrideCursor();
    if (!change) {
        refuse(tl("Some objects lie too far from the area of these systems, so nothing was changed. Check the coordinate system of the drawing and its unit."));
        return;
    }
    if (const auto middle = middleOfModel()) {
        (void)(*way)(*middle); // the accuracy is that of the last point
    }
    undoStack_.executeAndPush(std::move(change), document_);
    if (document_.currentSpace().isModel()) {
        canvasWidget_->zoomExtents(); // the other map may be thousands of kilometres of numbers away
    }
    appendHistory(tl("MAPCONVERT Moved from %1 to %2.").arg(coordinateSystemName(from), coordinateSystemName(system)));
    if (const auto accuracy = way->accuracy(); accuracy && *accuracy >= 0.01) {
        appendHistory(tl("The conversion between these systems is accurate to about %1 m.").arg(*accuracy));
    }
    if (tied) {
        appendHistory(tl("Constraints of the drawing were removed, as they held the lengths and directions of the old map."));
    }
}

void MainWindow::setupMap() {
    mapPanel_ = new MapPanel{{
        .run = [this](const char* command) { commandHandlers_.at(command)(); },
        .change = [this](model::MapContents contents) { changeMaps(std::move(contents), "MAP"); },
        .take = [this](const std::vector<FoundFeature>& features) { takeIntoDrawing(features); },
        .mark = [this](const FoundFeature* found) {
            canvasWidget_->setMarked(found != nullptr ? io::geo::objectsOf(found->map->features()[found->index]) : std::vector<model::EntityGeometry>{});
        },
    }, this};
    addDockWidget(Qt::RightDockWidgetArea, mapPanel_);
    mapPanel_->hide();
    connect(&MapStore::instance(), &MapStore::loaded, this, &MainWindow::showMapToZoom);
    connect(&MapServiceStore::instance(), &MapServiceStore::loaded, this, &MainWindow::showMapToZoom);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, mapPanel_, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) { // the user may have come back from QGIS
            QTimer::singleShot(0, this, &MainWindow::askForChangedMaps);
        }
    });
}

void MainWindow::toggleMap() {
    if (mapPanel_->isHidden() || isBehindTab(mapPanel_)) {
        showPanel(*mapPanel_);
    } else {
        mapPanel_->hide();
        giveKeyboardToDrawing();
    }
}

void MainWindow::changeMaps(model::MapContents contents, std::string_view name) {
    undoStack_.executeAndPush(std::make_unique<commands::SetMapContentsCommand>(std::move(contents), name), document_);
}

void MainWindow::askForMaps() {
    if (!isWholeDrawingShown()) {
        return;
    }
    canvasWidget_->cancelActiveTool();
    addMaps(QFileDialog::getOpenFileNames(this, tl("Add Map Files"), startFolder(), mapFilter()));
}

std::unique_ptr<commands::Command> MainWindow::systemForMaps(const std::string& proposed) {
    const int unit = document_.units() != model::DrawingUnits{} ? document_.units().insertUnit : kMetres;
    if (const auto known = proposed.empty() || middleOfModel() ? std::nullopt : geodesy::findSystem(proposed)) {
        return systemChange({known->code, known->name}, unit); // an empty drawing goes where the map is
    }
    CoordinateSystemDialog dialog{CoordinateSystemDialog::Purpose::Tell, {}, unit, middleOfModel(), this};
    dialog.choose(proposed);
    if (dialog.exec() != QDialog::Accepted || !dialog.system().isSet()) {
        return nullptr;
    }
    return systemChange(dialog.system(), dialog.unit());
}

void MainWindow::askForMapService() {
    if (!isWholeDrawingShown()) {
        return;
    }
    canvasWidget_->cancelActiveTool();
    MapServiceDialog dialog{this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    auto contents = document_.mapContents();
    std::vector<model::MapLayer> added;
    for (auto& [layer, opaque] : dialog.chosen()) {
        layer.name = freeName(QString::fromStdString(layer.name), contents.layers);
        MapServiceStore::instance().allow(QString::fromStdString(layer.file));
        if (layer.hasObjects()) {
            layer.color = kLayerColors[contents.layers.size() % kLayerColors.size()];
        }
        // Photos go to the bottom, and other pictures between them and the objects.
        const auto place = opaque ? contents.layers.end() : layer.hasObjects() ? contents.layers.begin() : std::ranges::find(contents.layers, false, &model::MapLayer::hasObjects);
        contents.layers.insert(place, layer);
        added.push_back(std::move(layer));
    }
    putMaps(std::move(contents), added, dialog.proposedSystem());
}

void MainWindow::askForPlot() {
    if (!isInModel()) {
        return;
    }
    canvasWidget_->cancelActiveTool();
    PlotSearchDialog dialog{this};
    if (dialog.exec() == QDialog::Accepted) {
        showPlots(dialog.chosen(), dialog.isToBeDrawn());
    }
}

void MainWindow::showPlots(io::geo::FeatureSet plots, bool draws) {
    const auto from = plots.system;
    if (!document_.coordinateSystem().isSet()) {
        auto system = systemForMaps(from);
        if (!system) {
            appendHistory(tl("MAPPLOT Nothing was done: the drawing has to have a coordinate system."));
            return;
        }
        undoStack_.executeAndPush(std::move(system), document_);
    }
    const auto way = geodesy::Conversion::fromFile(from, document_.coordinateSystem().code, MapSource{document_, {}}.metresPerUnit);
    const auto map = way ? std::make_shared<const io::geo::PlacedMap>(std::move(plots), [&](const core::geometry::Vec2& p) { return (*way)(p); }) : MapPtr{};
    if (!map || map->features().empty()) {
        appendHistory(tl("MAPPLOT The plot lies too far from the area of the coordinate system of the drawing."));
        return;
    }
    if (draws) {
        std::vector<FoundFeature> found;
        for (std::size_t i = 0; i < map->features().size(); ++i) {
            found.push_back({tl("Plots").toStdString(), map, i});
        }
        undoStack_.executeAndPush(std::make_unique<commands::PasteCommand>(drawnFrom(found, {}), core::geometry::Vec2{}, "MAPPLOT"), document_);
        appendHistory(tl("MAPPLOT Plots added to the drawing: %1").arg(found.size()));
    }
    canvasWidget_->rememberView();
    canvasWidget_->zoomTo(map->boundingBox());
}

void MainWindow::askAboutServers() {
    QStringList servers;
    for (const auto& layer : document_.mapContents().layers) {
        const auto address = QString::fromStdString(layer.file);
        if (!layer.isFile() && layer.visible && MapServiceStore::troubleOf(address).isEmpty() && !MapServiceStore::isAllowed(address)) {
            servers << MapServiceStore::serverOf(address);
        }
    }
    servers.removeDuplicates();
    servers.removeIf([this](const QString& server) { return refusedServers_.contains(server); });
    if (servers.isEmpty() || QApplication::activeModalWidget() != nullptr) {
        return;
    }
    refusedServers_ << servers; // not asked again, whatever the answer; the panel can connect later
    const auto answer = QMessageBox::question(this, tl("Maps from the Internet"), tl("This drawing shows maps from the internet. Connect to these servers? They will see your IP address and the places on the map that you look at.")
                                                                              + QStringLiteral("\n\n") + servers.join(QLatin1Char{'\n'}));
    if (answer != QMessageBox::Yes) {
        return;
    }
    const auto layers = document_.mapContents().layers;
    for (const auto& layer : layers) {
        if (const auto address = QString::fromStdString(layer.file); !layer.isFile() && servers.contains(MapServiceStore::serverOf(address))) {
            MapServiceStore::instance().allow(address);
        }
    }
}

void MainWindow::tellMissingMaps() {
    if (const auto troubles = MapServiceStore::instance().takePrintTroubles(); !troubles.isEmpty()) {
        QMessageBox::warning(this, tl("Maps from the Internet"), tl("These maps are not on the printout:") + QStringLiteral("\n\n") + troubles.join(QLatin1Char{'\n'}));
    }
}

void MainWindow::addMaps(const QStringList& files) {
    auto contents = document_.mapContents();
    std::string proposed;
    QStringList troubles;
    std::vector<model::MapLayer> added;
    for (const auto& chosen : files) {
        auto place = contents.layers.begin();
        for (const auto& one : mapsIn(QDir::cleanPath(QFileInfo{chosen}.absoluteFilePath()), this, proposed, troubles)) {
            if (one.source != model::MapLayer::Source::File) {
                model::MapLayer layer{.name = freeName(one.name, contents.layers), .file = one.file.toStdString(), .table = one.table, .visible = one.visible, .source = one.source};
                layer.style = one.style;
                layer.color = one.color.value_or(kLayerColors[contents.layers.size() % kLayerColors.size()]);
                added.push_back(layer);
                place = contents.layers.insert(place, std::move(layer)) + 1;
                continue;
            }
            QGuiApplication::setOverrideCursor(Qt::WaitCursor);
            const auto told = one.system.empty() ? systemOfMap(one.file, one.table) : one.system;
            QGuiApplication::restoreOverrideCursor();
            if (!told) {
                troubles << QStringLiteral("%1: %2").arg(one.name, told.error());
                continue;
            }
            model::MapLayer layer{.name = freeName(one.name, contents.layers), .file = one.file.toStdString(), .table = one.table, .system = one.system};
            layer.color = one.color.value_or(kLayerColors[contents.layers.size() % kLayerColors.size()]);
            layer.visible = one.visible;
            auto known = geodesy::describeSystem(*told);
            if (!known) {
                CoordinateSystemDialog dialog{CoordinateSystemDialog::Purpose::File, document_.coordinateSystem(), kMetres, std::nullopt, this};
                dialog.setWindowTitle(QStringLiteral("%1 – %2").arg(dialog.windowTitle(), one.name));
                if (dialog.exec() != QDialog::Accepted) {
                    continue;
                }
                layer.system = dialog.system().code;
                known = geodesy::describeSystem(layer.system);
            }
            if (proposed.empty() && known) {
                proposed = known->code;
            }
            added.push_back(layer);
            place = contents.layers.insert(place, std::move(layer)) + 1;
        }
    }
    if (!added.empty()) {
        putMaps(std::move(contents), added, proposed);
    }
    if (!troubles.isEmpty()) {
        QMessageBox::warning(this, tl("Add Map Files"), tl("Not everything was added:") + QStringLiteral("\n\n") + troubles.join(QLatin1Char{'\n'}));
    }
}

void MainWindow::putMaps(model::MapContents contents, const std::vector<model::MapLayer>& added, const std::string& proposed) {
    const bool first = !middleOfModel() && document_.mapContents().layers.empty();
    auto change = std::make_unique<commands::CompositeCommand>("MAPADD");
    if (!document_.coordinateSystem().isSet()) {
        auto system = systemForMaps(proposed);
        if (!system) {
            appendHistory(tl("MAPADD Nothing was added: a map can lie only under a drawing with a coordinate system."));
            return;
        }
        change->add(std::move(system));
    }
    change->add(std::make_unique<commands::SetMapContentsCommand>(std::move(contents)));
    undoStack_.executeAndPush(std::move(change), document_);
    appendHistory(tl("MAPADD Maps added under the drawing: %1").arg(added.size()));
    showPanel(*mapPanel_);
    const auto seen = std::ranges::find(added, true, &model::MapLayer::visible);
    if (first && seen != added.end()) {
        mapToZoom_ = {seen->file, seen->table};
        showMapToZoom();
    }
}

bool MainWindow::isInModel() {
    if (!isWholeDrawingShown()) {
        return false;
    }
    if (!document_.currentSpace().isModel()) {
        appendHistory(tl("Go to the model first."));
        return false;
    }
    return true;
}

bool MainWindow::isModelWithMaps() {
    if (!isInModel()) {
        return false;
    }
    if (document_.mapContents().layers.empty()) {
        appendHistory(tl("There are no maps under the drawing yet. Add them first."));
        return false;
    }
    return true;
}

void MainWindow::zoomToMap() {
    if (!isModelWithMaps()) {
        return;
    }
    const auto& layer = document_.mapContents().layers[mapPanel_->chosenLayer().value_or(0)];
    mapToZoom_ = {layer.file, layer.table};
    showMapToZoom();
}

void MainWindow::showMapToZoom() {
    const auto& layers = document_.mapContents().layers;
    const auto layer = std::ranges::find_if(layers, [&](const model::MapLayer& one) { return mapToZoom_ == std::pair{one.file, one.table}; });
    if (!mapToZoom_ || layer == layers.end() || !document_.currentSpace().isModel()) {
        mapToZoom_.reset();
        return;
    }
    if (!layer->isFile()) {
        const auto state = MapServiceStore::instance().state({document_, *layer});
        if (!state.service && state.kind == MapServiceStore::State::Kind::Loading) {
            return;
        }
        mapToZoom_.reset();
        const auto* known = state.service ? state.service->find(layer->table) : nullptr;
        const auto box = known != nullptr && known->degrees ? boxOnMap(*known->degrees, document_) : core::geometry::BoundingBox{};
        if (box.isValid()) {
            canvasWidget_->rememberView();
            canvasWidget_->zoomTo(box);
        } else {
            appendHistory(state.trouble.isEmpty() ? tl("MAPZOOM It is not known where this map lies.") : tl("MAPZOOM The map cannot be read: %1").arg(state.trouble));
        }
        return;
    }
    const auto reading = MapStore::instance().map({document_, *layer});
    if (!reading.isDone()) {
        return; // it comes back here when it is read
    }
    mapToZoom_.reset();
    if (reading.map && reading.map->boundingBox().isValid()) {
        canvasWidget_->rememberView();
        canvasWidget_->zoomTo(reading.map->boundingBox());
    } else {
        appendHistory(reading.map ? tl("MAPZOOM There are no objects of this map in the project area.") : tl("MAPZOOM The map cannot be read: %1").arg(reading.trouble));
    }
}

void MainWindow::askForMapArea() {
    if (!isInModel()) {
        return;
    }
    const auto first = tools::msg("MAPAREA Specify the first corner of the project area or [Whole maps (W)] <Whole maps>:");
    tellBeside(QString::fromStdString(core::text::language() == core::text::Language::English ? first.english() : first.polish()));
    const auto set = [this](std::optional<core::geometry::BoundingBox> area) {
        if (commandDock_ != nullptr && canvasWidget_->activeDrawTool() == ActiveDrawTool::None) {
            commandDock_->clearPrompt();
            canvasWidget_->setPromptOptions({});
        }
        auto contents = document_.mapContents();
        if (!area && !contents.area) {
            return;
        }
        contents.area = area;
        changeMaps(std::move(contents), "MAPAREA");
        appendHistory(area ? tl("MAPAREA Only what lies in the project area is read from maps.") : tl("MAPAREA Whole maps are read."));
    };
    canvasWidget_->requestWindow(
        {tl("Specify the first corner of the project area:"), tl("Specify the opposite corner:")}, tools::PromptChoices{first},
        [this, set](const std::optional<model::ViewArea>& area) {
            if (area) {
                set(boxOf(*area));
            } else if (commandDock_ != nullptr) {
                commandDock_->clearPrompt();
                canvasWidget_->setPromptOptions({});
            }
        },
        [set](const std::string&) { set(std::nullopt); }
    );
}

void MainWindow::identifyOnMap() {
    if (!isModelWithMaps()) {
        return;
    }
    if (mapPanel_->isHidden() || isBehindTab(mapPanel_)) {
        showPanel(*mapPanel_);
    }
    canvasWidget_->requestPlace(tl("Point at an object of a map (Enter ends):"), [this](std::optional<core::geometry::Vec2> at) {
        if (!at) {
            return;
        }
        constexpr double kReachPixels = 6.0;
        const double reach = canvasWidget_->viewport().pixelsToWorld(kReachPixels);
        std::vector<FoundFeature> found;
        for (const auto& layer : document_.mapContents().layers) {
            const auto map = objectsAt(document_, layer, core::geometry::BoundingBox{*at, *at}.inflated(reach));
            for (const auto index : map ? map->at(*at, reach) : std::vector<std::size_t>{}) {
                found.push_back({layer.name, map, index});
            }
        }
        constexpr std::size_t kMost = 100;
        found.resize(std::min(found.size(), kMost));
        mapPanel_->showFound(std::move(found));
        identifyOnMap(); // the next one
    });
}

void MainWindow::takeFromMap() {
    if (!isModelWithMaps()) {
        return;
    }
    canvasWidget_->requestWindow(
        {tl("Specify the first corner of a window with the objects to take:"), tl("Specify the opposite corner:")}, {},
        [this](const std::optional<model::ViewArea>& area) {
            if (!area) {
                return;
            }
            const auto box = boxOf(*area);
            std::vector<FoundFeature> found;
            for (const auto& layer : document_.mapContents().layers) {
                const auto map = objectsAt(document_, layer, box);
                for (const auto index : map ? map->touching(box) : std::vector<std::size_t>{}) {
                    found.push_back({layer.name, map, index});
                }
                if (layer.visible && layer.hasObjects() && !layer.isFile() && MapObjectStore::instance().at({document_, layer}, box).isPart) {
                    appendHistory(tl("MAPTAKE Not all objects of the layer %1 have been downloaded here. Zoom in and take them again.").arg(QString::fromStdString(layer.name)));
                }
            }
            takeIntoDrawing(found);
        },
        [](const std::string&) {}
    );
}

void MainWindow::takeIntoDrawing(const std::vector<FoundFeature>& features) {
    if (features.empty()) {
        appendHistory(tl("MAPTAKE There are no objects of the shown maps in this window."));
        return;
    }
    if (!isModelWithMaps()) {
        return;
    }
    const auto objects = drawnFrom(features, document_.mapContents().layers);
    undoStack_.executeAndPush(std::make_unique<commands::PasteCommand>(objects, core::geometry::Vec2{}, "MAPTAKE"), document_);
    appendHistory(tl("MAPTAKE Objects taken into the drawing with their data: %1").arg(features.size()));
}

void MainWindow::askForMapExport() {
    if (!isWholeDrawingShown()) {
        return;
    }
    canvasWidget_->cancelActiveTool();
    if (!document_.coordinateSystem().isSet()) {
        appendHistory(tl("MAPEXPORT First choose the coordinate system in which the drawing is."));
        chooseCoordinateSystem();
        if (!document_.coordinateSystem().isSet()) {
            return;
        }
    }
    const auto name = QFileInfo{documentDisplayName()}.completeBaseName() + QStringLiteral(".gpkg");
    exportMap(QFileDialog::getSaveFileName(this, tl("Export to a Map File"), QDir{startFolder()}.filePath(name),
                                           QStringLiteral("GeoPackage (*.gpkg);;Shapefile (*.shp);;GeoJSON (*.geojson)")));
}

std::vector<const model::Entity*> MainWindow::objectsForMap() const {
    std::vector<const model::Entity*> out;
    for (const auto id : canvasWidget_->selectedEntityIds()) {
        if (const auto* entity = document_.findEntity(id); entity != nullptr && entity->space.isModel()) {
            out.push_back(entity);
        }
    }
    if (!out.empty()) {
        return out;
    }
    for (const auto& entity : document_.entities()) {
        const auto* layer = document_.findLayer(entity.layerId);
        if (entity.space.isModel() && (layer == nullptr || (layer->visible && !layer->frozen))) {
            out.push_back(&entity);
        }
    }
    return out;
}

void MainWindow::exportMap(const QString& chosen) {
    const auto& code = document_.coordinateSystem().code;
    const auto words = geodesy::wordsOf(code);
    if (chosen.isEmpty() || !words) {
        return;
    }
    const auto written = QStringList{QStringLiteral("gpkg"), QStringLiteral("shp"), QStringLiteral("geojson"), QStringLiteral("json")};
    const auto file = written.contains(QFileInfo{chosen}.suffix().toLower()) ? chosen : chosen + QStringLiteral(".gpkg");
    const auto suffix = QFileInfo{file}.suffix().toLower();
    const bool shape = suffix == QLatin1String{"shp"};
    const bool package = suffix == QLatin1String{"gpkg"};
    const auto refuse = [&](const QString& why) { QMessageBox::warning(this, tl("Export to a Map File"), why); };
    if (package && mapFileParts(file).size() > 1) {
        refuse(tl("This file is open in another program. Close it there first, or choose another name."));
        return;
    }
    const double metres = MapSource{document_, {}}.metresPerUnit;
    const auto way = geodesy::Conversion::fromFile(shape || package ? code : std::string{"OGC:CRS84"}, code, metres);
    if (!way) {
        return;
    }
    const auto names = exportNames();
    constexpr double kExact = 0.001; // a millimetre
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const auto map = io::geo::mapExport(document_, objectsForMap(), [&](const core::geometry::Vec2& p) { return way->back(p); }, kExact / metres, names);
    const io::geo::SystemText system{QString::fromStdString(code).section(QLatin1Char{':'}, 1).toInt(), words->name, words->wkt, words->esri};
    std::expected<std::vector<OutFile>, QString> files;
    if (map.sheets.empty()) {
        files = std::unexpected{tl("There are no objects that a map can have.")};
    } else if (shape) {
        files = shapeFiles(file, map.sheets, system);
    } else if (package) {
        auto made = io::geo::geoPackageOf(map.sheets, system);
        if (made) {
            files->push_back({file, std::move(*made)});
        } else {
            files = std::unexpected{tl(made.error().c_str())};
        }
    } else {
        files->push_back({file, io::geo::geoJsonOf(map.sheets, names.layer)});
    }
    QGuiApplication::restoreOverrideCursor();
    if (!files) {
        refuse(files.error());
        return;
    }
    QStringList there; // the window asked only about the name that was typed
    for (const auto& one : *files) {
        if (one.path != file && one.path.endsWith(QLatin1String{".shp"}) && QFileInfo::exists(one.path)) {
            there << QFileInfo{one.path}.fileName();
        }
    }
    if (!there.isEmpty() && QMessageBox::question(this, tl("Export to a Map File"), tl("These files are there already. Replace them?") + QStringLiteral("\n\n") + there.join(QLatin1Char{'\n'})) != QMessageBox::Yes) {
        return;
    }
    if (const auto saved = save(*files); !saved) {
        refuse(saved.error());
        return;
    }
    std::ranges::for_each(*files, [](const OutFile& one) { MapStore::instance().forget(one.path); });
    std::size_t count = 0;
    std::ranges::for_each(map.sheets, [&](const io::geo::MapSheet& sheet) { count += sheet.set.features.size(); });
    appendHistory(tl("MAPEXPORT Objects written to the map: %1, layers: %2").arg(count).arg(map.sheets.size()));
    if (map.leftOut > 0) {
        appendHistory(tl("Left out, as maps have no such objects (dimensions, tables, images and others): %1").arg(map.leftOut));
    }
}

void MainWindow::askForChangedMaps() {
    if (QApplication::activeModalWidget() != nullptr) {
        return;
    }
    QStringList changed;
    QStringList names;
    for (const auto& file : MapStore::instance().changedFiles()) {
        if (std::ranges::contains(document_.mapContents().layers, file.toStdString(), &model::MapLayer::file)) {
            changed << file;
            names << QFileInfo{file}.fileName();
        }
    }
    if (changed.isEmpty()) {
        return;
    }
    const auto answer = QMessageBox::question(this, tl("Maps under the Drawing"), tl("Another program has changed these files. Read them again?") + QStringLiteral("\n\n") + names.join(QLatin1Char{'\n'}));
    for (const auto& file : changed) {
        if (answer == QMessageBox::Yes) {
            MapStore::instance().forget(file);
        } else {
            MapStore::instance().keep(file);
        }
    }
}

void MainWindow::takeFieldsOfMap() {
    if (!isModelWithMaps()) {
        return;
    }
    const auto layer = document_.mapContents().layers[mapPanel_->chosenLayer().value_or(0)];
    if (!layer.hasObjects()) {
        appendHistory(tl("MAPFIELDS This map has no fields."));
        return;
    }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const auto reading = layer.isFile() ? MapStore::instance().mapNow({document_, layer}) : MapStore::Reading{.map = MapObjectStore::instance().last({document_, layer}).map};
    QGuiApplication::restoreOverrideCursor();
    if (!layer.isFile() && (!reading.map || reading.map->features().empty())) {
        appendHistory(tl("MAPFIELDS Nothing of this map has been downloaded yet. Zoom to a place where it has objects."));
        return;
    }
    if (!reading.map || reading.map->fields().empty()) {
        appendHistory(reading.map ? tl("MAPFIELDS This map has no fields.") : tl("MAPFIELDS The map cannot be read: %1").arg(reading.trouble));
        return;
    }
    auto sets = document_.dataSets();
    auto set = std::ranges::find(sets, layer.name, &model::DataSet::name);
    if (set == sets.end()) {
        set = sets.insert(sets.end(), {layer.name, {}});
    }
    const auto before = set->fields.size();
    std::ranges::copy_if(reading.map->fields(), std::back_inserter(set->fields), [&, known = *set](const model::DataField& field) {
        return known.find(field.name) == nullptr;
    });
    const auto added = set->fields.size() - before;
    if (added > 0) {
        undoStack_.executeAndPush(std::make_unique<commands::SetDataSetsCommand>(std::move(sets)), document_);
    }
    appendHistory(tl("MAPFIELDS Fields added to the data set “%1”: %2").arg(QString::fromStdString(layer.name)).arg(added));
}

} // namespace pongocad::ui
