// MainWindow: the map on which the drawing lies.

#include <pongocad/ui/MainWindow.hpp>

#include "Translated.hpp"

#include <pongocad/core/commands/MapConversion.hpp>
#include <pongocad/geodesy/CoordinateSystems.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CoordinateSystemDialog.hpp>

#include <QGuiApplication>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>

#include <memory>
#include <utility>

namespace pongocad::ui {

namespace commands = core::commands;
namespace model = core::model;

namespace {

constexpr int kMetres = 6; ///< among insertUnits()

} // namespace

void MainWindow::registerMapCommands() {
    commandHandlers_.insert_or_assign("MAPSYSTEM", [this] { chooseCoordinateSystem(); });
    commandHandlers_.insert_or_assign("MAPCONVERT", [this] { convertToOtherMap(); });
}

void MainWindow::addMapMenu(QMenuBar* bar) {
    auto* menu = bar->addMenu(tl("&Map"));
    addMenuItem(menu, tl("&Coordinate System..."), QStringLiteral("MAPSYSTEM"), CadIconId::MapSystem);
    addMenuItem(menu, tl("Con&vert to Another System..."), QStringLiteral("MAPCONVERT"), CadIconId::MapConvert);
}

std::optional<core::geometry::Vec2> MainWindow::middleOfModel() const {
    const auto extents = document_.computeExtents(model::SpaceId{});
    return extents.isValid() ? std::optional{extents.center()} : std::nullopt;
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
    auto units = document_.units();
    if (chosen.isSet()) {
        units.insertUnit = dialog.unit();
    }
    if (chosen == now && units == document_.units()) {
        return;
    }
    auto change = std::make_unique<commands::CompositeCommand>("MAPSYSTEM");
    change->add(std::make_unique<commands::SetUnitsCommand>(units));
    change->add(std::make_unique<commands::SetCoordinateSystemCommand>(chosen));
    undoStack_.executeAndPush(std::move(change), document_);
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

} // namespace pongocad::ui
