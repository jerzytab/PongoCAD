// The Format menu: colours, points, scales, leader styles and names.

#include <pongocad/ui/DataSetsDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/tools/EntityProperties.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CurrentColorDialog.hpp>
#include <pongocad/ui/LeaderStyleDialog.hpp>
#include <pongocad/ui/MultilineStyleDialog.hpp>
#include <pongocad/ui/PointStyleDialog.hpp>
#include <pongocad/ui/RenameDialog.hpp>
#include <pongocad/ui/ScaleListDialog.hpp>

#include <QComboBox>
#include <QMenu>
#include <QMenuBar>
#include <QSignalBlocker>

#include <algorithm>

namespace pongocad::ui {

namespace commands = core::commands;

void MainWindow::registerFormatCommands() {
    commandHandlers_.insert_or_assign("COLOR", [this] { openCurrentColor(); });
    commandHandlers_.insert_or_assign("PTYPE", [this] { openPointStyle(); });
    commandHandlers_.insert_or_assign("SCALELISTEDIT", [this] { openScaleList(); });
    commandHandlers_.insert_or_assign("MLEADERSTYLE", [this] { openLeaderStyleDialog(); });
    commandHandlers_.insert_or_assign("MLSTYLE", [this] { openMultilineStyleDialog(); });
    commandHandlers_.insert_or_assign("RENAME", [this] { openRename(); });
    commandHandlers_.insert_or_assign("DATASETS", [this] { openDataSets(); });
}

void MainWindow::openCurrentColor() {
    CurrentColorDialog dialog{document_.activeColor(), this};
    if (dialog.exec() == QDialog::Accepted && dialog.color() != document_.activeColor()) {
        undoStack_.executeAndPush(std::make_unique<commands::SetActiveColorCommand>(dialog.color()), document_);
    }
}

bool MainWindow::isWholeDrawingShown() {
    if (blockEdit_) {
        appendHistory(tl("Close the block editor first."));
    }
    return !blockEdit_;
}

void MainWindow::openPointStyle() {
    if (!isWholeDrawingShown()) {
        return;
    }
    PointStyleDialog dialog{document_.pointStyle(), this};
    if (dialog.exec() == QDialog::Accepted && dialog.style() != document_.pointStyle()) {
        undoStack_.executeAndPush(std::make_unique<commands::SetPointStyleCommand>(dialog.style()), document_);
    }
}

void MainWindow::openScaleList() {
    if (!isWholeDrawingShown()) {
        return;
    }
    ScaleListDialog dialog{document_.scales(), this};
    if (dialog.exec() == QDialog::Accepted && dialog.scales() != document_.scales()) {
        undoStack_.executeAndPush(std::make_unique<commands::SetScalesCommand>(dialog.scales()), document_);
    }
}

void MainWindow::openRename() {
    if (!isWholeDrawingShown()) {
        return;
    }
    RenameDialog dialog{document_, [this](auto change) { undoStack_.executeAndPush(std::move(change), document_); }, this};
    dialog.exec();
}

void MainWindow::refreshLeaderStyles() {
    if (!mleaderStyleCombo_) {
        return;
    }
    const QSignalBlocker block{mleaderStyleCombo_};
    mleaderStyleCombo_->clear();
    for (const auto& style : document_.leaderStyles().styles) {
        mleaderStyleCombo_->addItem(QString::fromStdString(style.name));
    }
    mleaderStyleCombo_->setCurrentIndex(static_cast<int>(document_.leaderStyles().current));
}

void MainWindow::applyLeaderStyle(const QString& name) {
    const auto styleName = name.toStdString();
    auto change = std::make_unique<commands::CompositeCommand>("Leader style");
    auto table = document_.leaderStyles();
    const auto chosen = std::ranges::find(table.styles, styleName, &core::geometry::LeaderStyle::name);
    if (chosen == table.styles.end()) {
        return;
    }
    const auto index = static_cast<std::size_t>(chosen - table.styles.begin());
    if (index != table.current) {
        table.current = index;
        change->add(std::make_unique<commands::SetLeaderStylesCommand>(std::move(table)));
    }
    if (canvasWidget_) {
        std::vector<core::model::EntityId> leaders;
        for (const auto id : canvasWidget_->selectedEntityIds()) {
            const auto* entity = document_.findEntity(id);
            if (entity != nullptr && tools::takesLeaderStyle(entity->geometry)) {
                leaders.push_back(id);
            }
        }
        change->add(tools::makePropertyChange(document_, leaders, "leader_style", styleName));
    }
    if (!change->empty()) {
        undoStack_.executeAndPush(std::move(change), document_);
    }
}

void MainWindow::openLeaderStyleDialog() {
    LeaderStyleDialog dialog{document_, this, blockEdit_ ? StyleNames::Locked : StyleNames::Editable};
    if (dialog.exec() == QDialog::Accepted && dialog.styles() != document_.leaderStyles()) {
        undoStack_.executeAndPush(
            std::make_unique<commands::SetLeaderStylesCommand>(dialog.styles(), "MLEADERSTYLE", dialog.renames()), document_
        );
    }
}

void MainWindow::openMultilineStyleDialog() {
    MultilineStyleDialog dialog{document_, this, blockEdit_ ? StyleNames::Locked : StyleNames::Editable};
    if (dialog.exec() == QDialog::Accepted && dialog.styles() != document_.multilineStyles()) {
        undoStack_.executeAndPush(
            std::make_unique<commands::SetMultilineStylesCommand>(dialog.styles(), "MLSTYLE", dialog.renames()), document_
        );
    }
}

void MainWindow::openDataSets() {
    if (blockEdit_) {
        appendHistory(tl("DATASETS Close the block editor first: data sets belong to the whole drawing."));
        return;
    }
    DataSetsDialog dialog{document_.dataSets(), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    auto change = commands::changeDataSets(document_, dialog.sets());
    if (!change.command) {
        return;
    }
    undoStack_.executeAndPush(std::move(change.command), document_);
    if (change.losing > 0) {
        appendHistory(tl("DATASETS Objects that lost some of their data: %1. Undo brings them back.").arg(change.losing));
    }
}

QMenu* MainWindow::addFormatMenu(QMenuBar* bar) {
    auto* menu = bar->addMenu(tl("F&ormat"));
    addMenuItem(menu, tl("&Layer..."), QStringLiteral("LAYER"), CadIconId::LayerProps);
    addMenuItem(menu, tl("Layer St&ates Manager..."), QStringLiteral("LAYERSTATE"), CadIconId::LayerStateMgr);

    auto* layers = menu->addMenu(tl("Layer T&ools"));
    addMenuItem(layers, tl("&Make Object's Layer Current"), QStringLiteral("LAYMCUR"), CadIconId::LayerMakeCurrent);
    addMenuItem(layers, tl("Layer &Previous"), QStringLiteral("LAYERP"), CadIconId::LayerPrevious);
    addMenuItem(layers, tl("Layer &Walk..."), QStringLiteral("LAYWALK"), CadIconId::LayerWalk);
    layers->addSeparator();
    addMenuItem(layers, tl("Layer Matc&h"), QStringLiteral("LAYMCH"), CadIconId::LayerMatch);
    addMenuItem(layers, tl("&Change to Current Layer"), QStringLiteral("LAYCUR"), CadIconId::LayerChangeToCurrent);
    addMenuItem(layers, tl("Cop&y Objects to New Layer"), QStringLiteral("COPYTOLAYER"), CadIconId::LayerCopyObjects);
    layers->addSeparator();
    addMenuItem(layers, tl("Layer &Isolate"), QStringLiteral("LAYISO"), CadIconId::LayerIsolate);
    addMenuItem(layers, tl("Isolate Layer in Current &Viewport"), QStringLiteral("LAYVPI"), CadIconId::LayerVpFreeze);
    addMenuItem(layers, tl("Layer Uni&solate"), QStringLiteral("LAYUNISO"), CadIconId::LayerUnisolate);
    layers->addSeparator();
    addMenuItem(layers, tl("Layer &Off"), QStringLiteral("LAYOFF"), CadIconId::LayerOff);
    addMenuItem(layers, tl("&Turn All Layers On"), QStringLiteral("LAYON"), CadIconId::LayerOnAll);
    layers->addSeparator();
    addMenuItem(layers, tl("Layer &Freeze"), QStringLiteral("LAYFRZ"), CadIconId::LayerFreeze);
    addMenuItem(layers, tl("Tha&w All Layers"), QStringLiteral("LAYTHW"), CadIconId::LayerThawAll);
    layers->addSeparator();
    addMenuItem(layers, tl("Layer Loc&k"), QStringLiteral("LAYLCK"), CadIconId::LayerLock);
    addMenuItem(layers, tl("Layer Unloc&k"), QStringLiteral("LAYULK"), CadIconId::LayerUnlock);
    layers->addSeparator();
    addMenuItem(layers, tl("Layer Mer&ge"), QStringLiteral("LAYMRG"), CadIconId::LayerMerge);
    addMenuItem(layers, tl("Layer &Delete"), QStringLiteral("LAYDEL"), CadIconId::LayerDelete);

    addMenuItem(menu, tl("&Color..."), QStringLiteral("COLOR"), CadIconId::ColorWheel);
    addMenuItem(menu, tl("Li&netype..."), QStringLiteral("LINETYPE"));
    addMenuItem(menu, tl("Linetype Scal&e..."), QStringLiteral("LTSCALE"));
    addMenuItem(menu, tl("Show Line&weights"), QStringLiteral("LWEIGHT"), CadIconId::PropLineweightDefault);
    addMenuItem(menu, tl("&Fade Locked Layers"), QStringLiteral("LAYLOCKFADECTL"), CadIconId::LayerLock);
    addMenuItem(menu, tl("Scal&e List..."), QStringLiteral("SCALELISTEDIT"), CadIconId::ScaleList);
    menu->addSeparator();
    addMenuItem(menu, tl("Text &Style..."), QStringLiteral("STYLE"), CadIconId::TextStyle);
    addMenuItem(menu, tl("&Dimension Style..."), QStringLiteral("DIMSTYLE"), CadIconId::DimStyle);
    addMenuItem(menu, tl("Ta&ble Style..."), QStringLiteral("TABLESTYLE"), CadIconId::TableStyle);
    addMenuItem(menu, tl("Mult&ileader Style..."), QStringLiteral("MLEADERSTYLE"), CadIconId::MLeaderStyle);
    addMenuItem(menu, tl("&Multiline Style..."), QStringLiteral("MLSTYLE"), CadIconId::DrawMultiline);
    addMenuItem(menu, tl("&Point Style..."), QStringLiteral("PTYPE"), CadIconId::PointStyle);
    menu->addSeparator();
    addMenuItem(menu, tl("&Units..."), QStringLiteral("UNITS"), CadIconId::UnitsIcon);
    menu->addSeparator();
    addMenuItem(menu, tl("D&ata Sets..."), QStringLiteral("DATASETS"), CadIconId::DataExtraction);
    addMenuItem(menu, tl("&Rename..."), QStringLiteral("RENAME"), CadIconId::RenameIcon);
    return menu;
}

} // namespace pongocad::ui
