// VPORTS: the parts of the screen with the model, as the drawing keeps them.

#include <pongocad/ui/MainWindow.hpp>

#include "ModelPanes.hpp"
#include "ScreenPartsDialog.hpp"
#include "Translated.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/ui/CadIcons.hpp>

#include <QMenu>

namespace pongocad::ui {

namespace model = core::model;

void MainWindow::keepScreenParts() {
    if (activeDocTabIndex_ < 0) {
        return;
    }
    auto& kept = blockEdit_ ? blockEdit_->drawing : document_;
    if (blockEdit_ && !kept.currentSpace().isModel()) {
        return; // what was seen of the model then is not known
    }
    auto parts = blockEdit_ ? partsOf(blockEdit_->division, blockEdit_->viewport) : modelPanes_->parts();
    if (parts.size() == 1) {
        kept.setScreenParts({});
    } else if (model::areScreenParts(parts)) {
        kept.setScreenParts(std::move(parts));
    }
}

void MainWindow::showScreenParts(const std::vector<model::ScreenPart>& parts) {
    canvasWidget_->cancelActiveTool();
    canvasWidget_->leaveSheetView();
    switchToLayoutTab(0);
    canvasWidget_->rememberView();
    modelPanes_->show(parts);
    emit modelPanes_->divisionChanged();
}

void MainWindow::openNamedScreenParts() {
    if (blockEdit_) {
        appendHistory(tl("Viewports are saved in the drawing, not in a block. Close the block editor first."));
        return;
    }
    if (!document_.currentSpace().isModel()) {
        canvasWidget_->leaveSheetView();
        switchToLayoutTab(0); // to see what is saved
    }
    ScreenPartsDialog dialog{document_.namedScreenParts(), modelPanes_->parts(), this};
    dialog.exec();
    if (dialog.isChanged()) {
        undoStack_.executeAndPush(std::make_unique<core::commands::SetNamedScreenPartsCommand>(dialog.named()), document_);
    }
    if (dialog.chosen()) {
        showScreenParts(*dialog.chosen());
    }
}

void MainWindow::fillScreenPartsMenu(QMenu* menu) {
    menu->clear();
    addMenuItem(menu, tl("&1 Viewport"), QStringLiteral("VPORTS1"), CadIconId::SheetView);
    addMenuItem(menu, tl("&2 Viewports"), QStringLiteral("VPORTS2"), CadIconId::SheetViews2);
    addMenuItem(menu, tl("&3 Viewports"), QStringLiteral("VPORTS3"), CadIconId::SheetViews3);
    addMenuItem(menu, tl("&4 Viewports"), QStringLiteral("VPORTS4"), CadIconId::SheetViews4);
    menu->addSeparator();
    if (!blockEdit_ && !document_.namedScreenParts().empty()) {
        for (const auto& saved : document_.namedScreenParts()) {
            auto text = QString::fromStdString(saved.name);
            text.replace(QLatin1Char{'&'}, QStringLiteral("&&"));
            menu->addAction(text, this, [this, parts = saved.parts] { showScreenParts(parts); });
        }
        menu->addSeparator();
    }
    addMenuItem(menu, tl("&Save and Change..."), QStringLiteral("NAMEDVPORTS"), CadIconId::NamedViews);
}

} // namespace pongocad::ui
