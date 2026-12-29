// The Modify menu and those of its commands that open a window.

#include <pongocad/ui/MainWindow.hpp>

#include "Translated.hpp"

#include <pongocad/core/commands/BlockAttributes.hpp>
#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/RasterImage.hpp>
#include <pongocad/core/model/References.hpp>
#include <pongocad/ui/AttributeDialogs.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/GradientDialog.hpp>
#include <pongocad/ui/HatchDialog.hpp>
#include <pongocad/ui/ImageAdjustDialog.hpp>
#include <pongocad/ui/MultilineEditDialog.hpp>

#include <QMenu>
#include <QMenuBar>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace geo = core::geometry;
namespace model = core::model;
namespace commands = core::commands;

void MainWindow::registerModifyCommands() {
    const auto on = [this](std::string_view name, void (MainWindow::*edit)()) {
        commandHandlers_.insert_or_assign(std::string{name}, [this, edit] { withSelected([this, edit] { (this->*edit)(); }); });
    };
    on("HATCHEDIT", &MainWindow::editHatches);
    on("IMAGEADJUST", &MainWindow::adjustImages);
    on("EATTEDIT", &MainWindow::editAttributeValues);
    commandHandlers_.insert_or_assign("ATTEDIT", [this] { replaceAttributeValues(); });
    commandHandlers_.insert_or_assign("BATTMAN", [this] { manageBlockAttributes(); });
    commandHandlers_.insert_or_assign("BLOCKDESC", [this] { describeBlock(); });
}

void MainWindow::withSelected(std::function<void()> action) {
    if (!canvasWidget_) {
        return;
    }
    if (!canvasWidget_->selectedEntityIds().empty()) {
        action();
        return;
    }
    canvasWidget_->toolSettings().objectsPicked = false;
    selectionAction_ = std::move(action);
    canvasWidget_->startDrawTool(tools::ToolKind::PickObjects);
}

void MainWindow::selectionPicked(tools::ToolKind kind) {
    if (!selectionAction_ || kind != tools::ToolKind::PickObjects) {
        return;
    }
    auto action = std::exchange(selectionAction_, {});
    if (canvasWidget_->toolSettings().objectsPicked) {
        // Not from within the click that ended the tool.
        QMetaObject::invokeMethod(this, std::move(action), Qt::QueuedConnection);
    }
}

template <typename Geometry>
std::vector<model::Entity> MainWindow::selectedOf(const QString& whenNone) {
    std::vector<model::Entity> out;
    for (const auto id : canvasWidget_->selectedEntityIds()) {
        const auto* entity = document_.findEntity(id);
        if (entity != nullptr && std::holds_alternative<Geometry>(entity->geometry)) {
            out.push_back(*entity);
        }
    }
    if (out.empty()) {
        appendHistory(whenNone);
    }
    return out;
}
template std::vector<model::Entity> MainWindow::selectedOf<model::Insert>(const QString& whenNone);

namespace {

/// Gives `hatch` what differs between the settings before and after the window.
void change(geo::Hatch& hatch, const tools::ToolSettings& before, const tools::ToolSettings& after, geo::Angle level) {
    if (hatch.gradient) {
        if (after.gradient != before.gradient) {
            hatch.gradient = after.gradient;
        }
        if (!geo::isClose(after.gradientRotation, before.gradientRotation)) {
            hatch.rotation = geo::Angle::fromDegrees(after.gradientRotation) + level;
        }
        return;
    }
    if (after.hatchPattern != before.hatchPattern) {
        if (const auto* pattern = geo::findHatchPattern(after.hatchPattern)) {
            hatch.pattern = *pattern;
        }
    }
    if (!geo::isClose(after.hatchScale, before.hatchScale)) {
        hatch.scale = after.hatchScale;
    }
    if (!geo::isClose(after.hatchRotation, before.hatchRotation)) {
        hatch.rotation = geo::Angle::fromDegrees(after.hatchRotation) + level;
    }
}

} // namespace

void MainWindow::editHatches() {
    auto before = selectedOf<geo::Hatch>(tl("HATCHEDIT There are no hatches among the selected objects."));
    if (before.empty()) {
        return;
    }
    // One window does not have both: the first object decides which of them are changed.
    const auto first = std::get<geo::Hatch>(before.front().geometry);
    std::erase_if(before, [&](const model::Entity& entity) {
        const auto& hatch = std::get<geo::Hatch>(entity.geometry);
        return hatch.cover || hatch.gradient.has_value() != first.gradient.has_value();
    });
    if (before.empty()) {
        appendHistory(tl("HATCHEDIT There are no hatches among the selected objects."));
        return;
    }
    const auto level = document_.ucs().angle;
    const double turn = (first.rotation - level).normalizedTwoPi().degrees();
    auto settings = canvasWidget_->toolSettings();
    if (first.gradient) {
        settings.gradient = *first.gradient;
        settings.gradientRotation = turn;
        GradientDialog dialog{settings, this, document_.units()};
        dialog.setEditing();
        settings = dialog.settings(); // the window rounds
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        applyHatchChange(std::move(before), settings, dialog.settings());
        return;
    }
    settings.hatchPattern = first.pattern.name;
    settings.hatchScale = first.scale;
    settings.hatchRotation = turn;
    HatchDialog dialog{settings, this, document_.units()};
    dialog.setEditing();
    settings = dialog.settings();
    connectPatternFiles(dialog);
    if (dialog.exec() == QDialog::Accepted) {
        applyHatchChange(std::move(before), settings, dialog.settings());
    }
}

void MainWindow::applyHatchChange(
    std::vector<model::Entity> before, const tools::ToolSettings& was, const tools::ToolSettings& now
) {
    auto after = before;
    for (auto& entity : after) {
        change(std::get<geo::Hatch>(entity.geometry), was, now, document_.ucs().angle);
    }
    appendHistory(tl("HATCHEDIT Hatches changed: %1").arg(after.size()));
    undoStack_.executeAndPush(
        std::make_unique<commands::ModifyEntitiesCommand>(std::move(before), std::move(after), "HATCHEDIT"), document_
    );
}

void MainWindow::adjustImages() {
    auto before = selectedOf<model::RasterImage>(tl("IMAGEADJUST There are no images among the selected objects."));
    if (before.empty()) {
        return;
    }
    ImageAdjustDialog dialog{std::get<model::RasterImage>(before.front().geometry), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    auto after = before;
    for (auto& entity : after) {
        entity.geometry = dialog.adjusted(std::get<model::RasterImage>(entity.geometry));
    }
    undoStack_.executeAndPush(
        std::make_unique<commands::ModifyEntitiesCommand>(std::move(before), std::move(after), "IMAGEADJUST"), document_
    );
}

void MainWindow::editAttributeValues() {
    const auto inserts = selectedOf<model::Insert>(tl("EATTEDIT Select a block with attributes."));
    if (inserts.empty()) {
        return;
    }
    const auto with = std::ranges::find_if(inserts, [](const model::Entity& entity) {
        return !model::attributesOf(*std::get<model::Insert>(entity.geometry).block).empty();
    });
    if (with == inserts.end()) {
        appendHistory(tl("EATTEDIT This block has no attributes."));
        return;
    }
    AttributeValuesDialog dialog{std::get<model::Insert>(with->geometry), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    auto after = *with;
    after.geometry = dialog.insert();
    undoStack_.executeAndPush(
        std::make_unique<commands::ModifyEntitiesCommand>(std::vector{*with}, std::vector{std::move(after)}, "EATTEDIT"), document_
    );
}

void MainWindow::replaceAttributeValues() {
    if (!canvasWidget_) {
        return;
    }
    const auto ids = canvasWidget_->selectedEntityIds();
    ReplaceAttributesDialog dialog{document_, {ids.begin(), ids.end()}, this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    auto replaced = commands::replaceAttributes(document_, dialog.replacement());
    if (replaced.change) {
        undoStack_.executeAndPush(std::move(replaced.change), document_);
    }
    appendHistory(tl("ATTEDIT Values changed: %1").arg(replaced.values));
}

std::string MainWindow::selectedBlock() const {
    if (canvasWidget_) {
        for (const auto id : canvasWidget_->selectedEntityIds()) {
            const auto* entity = document_.findEntity(id);
            if (const auto* insert = entity != nullptr ? std::get_if<model::Insert>(&entity->geometry) : nullptr) {
                return insert->blockName();
            }
        }
    }
    return {};
}

void MainWindow::manageBlockAttributes() {
    if (!isWholeDrawingShown()) {
        return;
    }
    BlockAttributesDialog dialog{
        document_, [this](auto change) { undoStack_.executeAndPush(std::move(change), document_); }, selectedBlock(), this
    };
    dialog.exec();
}

void MainWindow::describeBlock() {
    if (!isWholeDrawingShown()) {
        return;
    }
    if (ownBlocks(document_).empty()) {
        appendHistory(tl("BLOCKDESC This drawing has no blocks yet."));
        return;
    }
    BlockDescriptionDialog dialog{document_, selectedBlock(), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto known = document_.findBlock(dialog.block());
    if (known && known->traits.description != dialog.description()) {
        undoStack_.executeAndPush(commands::describeBlock(document_, dialog.block(), dialog.description()), document_);
    }
}

void MainWindow::chooseMultilineEdit() {
    MultilineEditDialog dialog{this};
    if (dialog.exec() == QDialog::Accepted && canvasWidget_) {
        canvasWidget_->toolSettings().multilineEdit = dialog.edit();
        canvasWidget_->startDrawTool(tools::ToolKind::MultilineEdit);
    }
}

QMenu* MainWindow::addModifyMenu(QMenuBar* bar) {
    auto* menu = bar->addMenu(tl("&Modify"));
    addMenuItem(menu, tl("&Properties"), QStringLiteral("PROPERTIES"), CadIconId::PropertiesPalette);
    addMenuItem(menu, tl("&Match Properties"), QStringLiteral("MATCHPROP"), CadIconId::MatchProperties);
    addMenuItem(menu, tl("Change to B&yLayer"), QStringLiteral("SETBYLAYER"), CadIconId::SetByLayer);
    addObjectMenu(*menu);

    auto* clip = menu->addMenu(tl("&Clip"));
    addMenuItem(clip, tl("&Image"), QStringLiteral("IMAGECLIP"), CadIconId::RasterImage);
    addMenuItem(clip, tl("&Viewport"), QStringLiteral("VPCLIP"), CadIconId::SheetView);
    addMenuItem(clip, tl("&Reference"), QStringLiteral("XCLIP"), CadIconId::ExternalRefs);

    auto* scale = menu->addMenu(tl("Annotative &Object Scale"));
    addMenuItem(scale, tl("Add &Current Scale"), QStringLiteral("AIOBJECTSCALEADD"));
    addMenuItem(scale, tl("&Delete Current Scale"), QStringLiteral("AIOBJECTSCALEREMOVE"));
    addMenuItem(scale, tl("&Add/Delete Scales..."), QStringLiteral("OBJECTSCALE"));

    menu->addSeparator();
    addMenuItem(menu, tl("&Erase"), QStringLiteral("ERASE"), CadIconId::ModErase);
    addMenuItem(menu, tl("&Copy"), QStringLiteral("COPY"), CadIconId::ModCopy);
    addMenuItem(menu, tl("M&irror"), QStringLiteral("MIRROR"), CadIconId::ModMirror);
    addMenuItem(menu, tl("Off&set"), QStringLiteral("OFFSET"), CadIconId::ModOffset);
    addMenuItem(menu, tl("&Array"), QStringLiteral("ARRAY"), CadIconId::ModArray);
    addMenuItem(menu, tl("Array in a &Window..."), QStringLiteral("ARRAYCLASSIC"), CadIconId::ModArray);
    menu->addSeparator();
    addMenuItem(menu, tl("Mo&ve"), QStringLiteral("MOVE"), CadIconId::ModMove);
    addMenuItem(menu, tl("&Rotate"), QStringLiteral("ROTATE"), CadIconId::ModRotate);
    addMenuItem(menu, tl("Sca&le"), QStringLiteral("SCALE"), CadIconId::ModScale);
    addMenuItem(menu, tl("Al&ign"), QStringLiteral("ALIGN"), CadIconId::ModAlign);
    addMenuItem(menu, tl("Stretc&h"), QStringLiteral("STRETCH"), CadIconId::ModStretch);
    addMenuItem(menu, tl("Len&gthen"), QStringLiteral("LENGTHEN"), CadIconId::ModLengthen);
    menu->addSeparator();
    addMenuItem(menu, tl("&Trim"), QStringLiteral("TRIM"), CadIconId::ModTrim);
    addMenuItem(menu, tl("Exten&d"), QStringLiteral("EXTEND"), CadIconId::ModExtend);
    addMenuItem(menu, tl("Brea&k"), QStringLiteral("BREAK"), CadIconId::ModBreak);
    addMenuItem(menu, tl("&Join"), QStringLiteral("JOIN"), CadIconId::ModJoin);
    addMenuItem(menu, tl("&Chamfer"), QStringLiteral("CHAMFER"), CadIconId::ModChamfer);
    addMenuItem(menu, tl("&Fillet"), QStringLiteral("FILLET"), CadIconId::ModFillet);
    addMenuItem(menu, tl("&Blend Curves"), QStringLiteral("BLEND"), CadIconId::ModBlend);

    menu->addSeparator();
    auto* regions = menu->addMenu(tl("Regio&n Editing"));
    addMenuItem(regions, tl("&Union"), QStringLiteral("UNION"));
    addMenuItem(regions, tl("&Subtract"), QStringLiteral("SUBTRACT"));
    addMenuItem(regions, tl("&Intersect"), QStringLiteral("INTERSECT"));
    addMenuItem(menu, tl("Cha&nge Space"), QStringLiteral("CHSPACE"), CadIconId::ChangeSpace);
    addMenuItem(menu, tl("E&xplode"), QStringLiteral("EXPLODE"), CadIconId::ModExplode);
    return menu;
}

/// In the order of AutoCAD.
void MainWindow::addObjectMenu(QMenu& modify) {
    auto* menu = modify.addMenu(tl("&Object"));
    auto* reference = menu->addMenu(tl("&External Reference"));
    addMenuItem(reference, tl("&Bind"), QStringLiteral("XBIND"), CadIconId::ExternalRefs);
    addMenuItem(reference, tl("&Frame"), QStringLiteral("XCLIPFRAME"));
    auto* image = menu->addMenu(tl("&Image"));
    addMenuItem(image, tl("&Adjust..."), QStringLiteral("IMAGEADJUST"), CadIconId::RasterImage);
    addMenuItem(image, tl("&Quality"), QStringLiteral("IMAGEQUALITY"));
    addMenuItem(image, tl("&Transparency"), QStringLiteral("TRANSPARENCY"));
    addMenuItem(image, tl("&Frame"), QStringLiteral("IMAGEFRAME"));
    menu->addSeparator();
    addMenuItem(menu, tl("Hatc&h..."), QStringLiteral("HATCHEDIT"), CadIconId::DrawHatch);
    addMenuItem(menu, tl("&Polyline"), QStringLiteral("PEDIT"), CadIconId::ModPolyline);
    addMenuItem(menu, tl("&Spline"), QStringLiteral("SPLINEDIT"), CadIconId::DrawSpline);
    auto* leader = menu->addMenu(tl("M&ultileader"));
    addMenuItem(leader, tl("&Add Leader"), QStringLiteral("AIMLEADEREDITADD"), CadIconId::MLeaderStyle);
    addMenuItem(leader, tl("&Remove Leader"), QStringLiteral("AIMLEADEREDITREMOVE"));
    addMenuItem(leader, tl("A&lign"), QStringLiteral("MLEADERALIGN"));
    addMenuItem(leader, tl("&Collect"), QStringLiteral("MLEADERCOLLECT"));
    addMenuItem(menu, tl("&Multiline"), QStringLiteral("MLEDIT"), CadIconId::DrawMultiline);
    menu->addSeparator();
    auto* attribute = menu->addMenu(tl("&Attribute"));
    addMenuItem(attribute, tl("&Single..."), QStringLiteral("EATTEDIT"));
    addMenuItem(attribute, tl("&Global..."), QStringLiteral("ATTEDIT"));
    addMenuItem(attribute, tl("&Block Attribute Manager..."), QStringLiteral("BATTMAN"));
    addMenuItem(menu, tl("&Block Description..."), QStringLiteral("BLOCKDESC"));
    auto* text = menu->addMenu(tl("&Text"));
    addMenuItem(text, tl("&Edit..."), QStringLiteral("TEXTEDIT"), CadIconId::DrawMText);
    addMenuItem(text, tl("S&cale"), QStringLiteral("SCALETEXT"));
    addMenuItem(text, tl("&Justify"), QStringLiteral("JUSTIFYTEXT"));
    addMenuItem(text, tl("Align in a &Line"), QStringLiteral("TEXTALIGN"));
}

} // namespace pongocad::ui
