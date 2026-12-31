// MainWindow: the map on which the drawing lies, and files of maps under it.

#include <pongocad/ui/MainWindow.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <pongocad/core/commands/DataCommands.hpp>
#include <pongocad/core/commands/MapConversion.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/geodesy/CoordinateSystems.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/CoordinateSystemDialog.hpp>
#include <pongocad/ui/MapPanel.hpp>

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>

#include <algorithm>
#include <array>
#include <iterator>
#include <map>
#include <memory>
#include <set>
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

} // namespace

void MainWindow::registerMapCommands() {
    commandHandlers_.insert_or_assign("MAPSYSTEM", [this] { chooseCoordinateSystem(); });
    commandHandlers_.insert_or_assign("MAPCONVERT", [this] { convertToOtherMap(); });
    commandHandlers_.insert_or_assign("MAP", [this] { toggleMap(); });
    commandHandlers_.insert_or_assign("MAPADD", [this] { askForMaps(); });
    commandHandlers_.insert_or_assign("MAPAREA", [this] { askForMapArea(); });
    commandHandlers_.insert_or_assign("MAPZOOM", [this] { zoomToMap(); });
    commandHandlers_.insert_or_assign("MAPIDENTIFY", [this] { identifyOnMap(); });
    commandHandlers_.insert_or_assign("MAPTAKE", [this] { takeFromMap(); });
    commandHandlers_.insert_or_assign("MAPFIELDS", [this] { takeFieldsOfMap(); });
}

void MainWindow::addMapMenu(QMenuBar* bar) {
    auto* menu = bar->addMenu(tl("&Map"));
    addMenuItem(menu, tl("Map &Panel"), QStringLiteral("MAP"), CadIconId::MapLayers);
    addMenuItem(menu, tl("&Add Map Files..."), QStringLiteral("MAPADD"), CadIconId::MapAdd);
    addMenuItem(menu, tl("Project A&rea"), QStringLiteral("MAPAREA"), CadIconId::MapArea);
    addMenuItem(menu, tl("&Zoom to Layer"), QStringLiteral("MAPZOOM"), CadIconId::ZoomExtents);
    menu->addSeparator();
    addMenuItem(menu, tl("&Identify Objects"), QStringLiteral("MAPIDENTIFY"), CadIconId::MapIdentify);
    addMenuItem(menu, tl("&Take into the Drawing"), QStringLiteral("MAPTAKE"), CadIconId::MapTake);
    addMenuItem(menu, tl("&Fields as a Data Set"), QStringLiteral("MAPFIELDS"), CadIconId::MapFields);
    menu->addSeparator();
    addMenuItem(menu, tl("&Coordinate System..."), QStringLiteral("MAPSYSTEM"), CadIconId::MapSystem);
    addMenuItem(menu, tl("Con&vert to Another System..."), QStringLiteral("MAPCONVERT"), CadIconId::MapConvert);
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

void MainWindow::addMaps(const QStringList& files) {
    auto contents = document_.mapContents();
    std::string proposed;
    QStringList added;
    for (const auto& chosen : files) {
        const auto file = QDir::cleanPath(QFileInfo{chosen}.absoluteFilePath());
        const auto name = QFileInfo{file}.fileName();
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        const auto told = systemOfMap(file);
        QGuiApplication::restoreOverrideCursor();
        if (!told) {
            QMessageBox::warning(this, tl("Add Map Files"), QStringLiteral("%1\n\n%2").arg(name, told.error()));
            continue;
        }
        model::MapLayer layer{.name = freeName(QFileInfo{file}.completeBaseName(), contents.layers), .file = file.toStdString()};
        layer.color = kLayerColors[contents.layers.size() % kLayerColors.size()];
        auto known = geodesy::describeSystem(*told);
        if (!known) {
            CoordinateSystemDialog dialog{CoordinateSystemDialog::Purpose::File, document_.coordinateSystem(), kMetres, std::nullopt, this};
            dialog.setWindowTitle(QStringLiteral("%1 – %2").arg(dialog.windowTitle(), name));
            if (dialog.exec() != QDialog::Accepted) {
                continue;
            }
            layer.system = dialog.system().code;
            known = geodesy::describeSystem(layer.system);
        }
        if (proposed.empty() && known) {
            proposed = known->code;
        }
        contents.layers.insert(contents.layers.begin(), std::move(layer));
        added << file;
    }
    if (added.isEmpty()) {
        return;
    }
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
    if (first) {
        mapToZoom_ = added.front();
        showMapToZoom();
    }
}

bool MainWindow::isModelWithMaps() {
    if (!isWholeDrawingShown()) {
        return false;
    }
    if (!document_.currentSpace().isModel()) {
        appendHistory(tl("Go to the model first."));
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
    const auto& layers = document_.mapContents().layers;
    mapToZoom_ = QString::fromStdString(layers[mapPanel_->chosenLayer().value_or(0)].file);
    showMapToZoom();
}

void MainWindow::showMapToZoom() {
    const auto& layers = document_.mapContents().layers;
    const auto layer = std::ranges::find(layers, mapToZoom_.toStdString(), &model::MapLayer::file);
    if (mapToZoom_.isEmpty() || layer == layers.end() || !document_.currentSpace().isModel()) {
        mapToZoom_.clear();
        return;
    }
    const auto reading = MapStore::instance().map({document_, *layer});
    if (!reading.isDone()) {
        return; // it comes back here when it is read
    }
    mapToZoom_.clear();
    if (reading.map && reading.map->boundingBox().isValid()) {
        canvasWidget_->rememberView();
        canvasWidget_->zoomTo(reading.map->boundingBox());
    } else {
        appendHistory(reading.map ? tl("MAPZOOM There are no objects of this map in the project area.") : tl("MAPZOOM The map cannot be read: %1").arg(reading.trouble));
    }
}

void MainWindow::askForMapArea() {
    if (!isWholeDrawingShown()) {
        return;
    }
    if (!document_.currentSpace().isModel()) {
        appendHistory(tl("Go to the model first."));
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
            const auto reading = layer.visible ? MapStore::instance().map({document_, layer}) : MapStore::Reading{};
            for (const auto index : reading.map ? reading.map->at(*at, reach) : std::vector<std::size_t>{}) {
                found.push_back({layer.name, reading.map, index});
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
                const auto reading = layer.visible ? MapStore::instance().map({document_, layer}) : MapStore::Reading{};
                for (const auto index : reading.map ? reading.map->touching(box) : std::vector<std::size_t>{}) {
                    found.push_back({layer.name, reading.map, index});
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

void MainWindow::takeFieldsOfMap() {
    if (!isModelWithMaps()) {
        return;
    }
    const auto layer = document_.mapContents().layers[mapPanel_->chosenLayer().value_or(0)];
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const auto reading = MapStore::instance().mapNow({document_, layer});
    QGuiApplication::restoreOverrideCursor();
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
