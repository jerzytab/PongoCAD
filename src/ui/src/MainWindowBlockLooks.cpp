// MainWindow: the looks of the block being edited. Which one is shown is not a
// change of the block, so it is neither saved nor undone.

#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/ui/BlockLooksDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include <QAction>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>

#include <algorithm>

#include "Translated.hpp"

namespace pongocad::ui {

namespace model = core::model;

void MainWindow::addBlockLookControls(QHBoxLayout& row) {
    auto* button = new QPushButton{tl("Looks"), blockEditBar_};
    button->setObjectName(QStringLiteral("blockLooks"));
    button->setToolTip(tl("Several looks in one block, e.g. a door from above and from the front"));
    button->setFocusPolicy(Qt::NoFocus);
    auto* menu = new QMenu{button};
    menu->setToolTipsVisible(true);
    const auto add = [&](const QString& text, const QString& hint, const char* command) {
        auto* action = menu->addAction(text, this, [this, command] { commandHandlers_.at(command)(); });
        action->setObjectName(QLatin1String{command});
        action->setToolTip(hint);
        return action;
    };
    add(tl("Edit Looks..."), tl("Adds, names, orders and deletes looks"), "BVSTATE");
    menu->addSeparator();
    add(tl("Show Selected Objects"), tl("The selected objects are seen in the look shown now"), "BVSHOW");
    add(tl("Hide Selected Objects"), tl("The selected objects are not seen in the look shown now"), "BVHIDE");
    menu->addSeparator();
    add(tl("Move Grip of a List"), tl("Where inserts have the grip that opens the list; its mark can be clicked too"), "BLISTGRIP");
    auto* others = add(tl("Objects of Other Looks"), tl("Shows them faded, so that they can be selected too"), "BVMODE");
    others->setCheckable(true);
    connect(menu, &QMenu::aboutToShow, this, [this, others] { others->setChecked(document_.othersShown()); });
    button->setMenu(menu);
    row.addWidget(button);

    blockLook_ = new QComboBox{blockEditBar_};
    blockLook_->setObjectName(QStringLiteral("blockLook"));
    blockLook_->setToolTip(tl("The look shown; new objects belong to it alone"));
    blockLook_->setFocusPolicy(Qt::NoFocus);
    constexpr int kShortest = 12;
    blockLook_->setMinimumContentsLength(kShortest);
    connect(blockLook_, &QComboBox::activated, this, [this](int at) { showBlockLook(blockLook_->itemData(at).toUInt()); });
    row.addWidget(blockLook_);
}

void MainWindow::refreshBlockLooks() {
    if (blockLook_ == nullptr) {
        return;
    }
    const auto* behavior = blockEdit_ ? document_.blockBehavior() : nullptr;
    const bool any = behavior != nullptr && !behavior->looks.empty();
    blockLook_->setVisible(any);
    if (!any) {
        return;
    }
    const QSignalBlocker quiet{blockLook_};
    blockLook_->clear();
    blockLook_->addItem(tl("All looks"), 0U);
    for (const auto& look : behavior->looks.all) {
        blockLook_->addItem(QString::fromStdString(look.name), look.bit);
    }
    blockLook_->setCurrentIndex(std::max(blockLook_->findData(document_.shownLook()), 0));
}

void MainWindow::showBlockLook(std::uint32_t bit) {
    canvasWidget_->cancelActiveTool();
    canvasWidget_->clearSelection();
    document_.setShownLook(bit);
    refreshBlockLooks();
    canvasWidget_->update();
}

void MainWindow::editBlockLooks() {
    const auto* behavior = document_.blockBehavior();
    if (behavior == nullptr) {
        appendHistory(tl("BVSTATE Works while a block is edited: open one with BEDIT."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    const auto shown = document_.shownLook();
    const auto before = behavior->looks;
    const auto known = std::ranges::find(before.all, shown, &model::BlockLooks::Look::bit);
    BlockLooksDialog dialog{before, known != before.all.end() ? QString::fromStdString(known->name) : QString{}, this};
    if (dialog.exec() != QDialog::Accepted || dialog.looks() == before) {
        return;
    }
    auto looks = dialog.looks();
    auto others = *behavior;
    others.looks = {};
    if (!looks.empty() && others.has(looks.name)) {
        appendHistory(tl("BVSTATE A parameter or list named “%1” is there already.").arg(QString::fromStdString(looks.name)));
        return;
    }
    if (before.empty()) { // over the block, clear of the grip at its base
        constexpr double kGap = 0.1;
        const auto box = document_.computeExtents(model::SpaceId::model());
        looks.position = box.isValid() ? core::geometry::Vec2{box.center().x, box.max.y + kGap * std::max(box.width(), box.height())}
                                       : core::geometry::Vec2{};
    }
    const auto added = std::ranges::find_if(looks.all, [&](const auto& look) { return (look.bit & before.bits()) == 0; });
    const auto next = added != looks.all.end() ? added->bit : (looks.bits() & shown) != 0 || looks.empty() ? shown : looks.all.front().bit;
    undoStack_.executeAndPush(core::commands::changeBlockLooks(document_, std::move(looks), shown), document_);
    showBlockLook(next);
}

void MainWindow::showSelectedInLook(bool shown) {
    const std::string_view command = shown ? "BVSHOW" : "BVHIDE";
    const auto say = [&](const QString& text) { appendHistory(QLatin1String{command} + QLatin1Char{' '} + text); };
    const auto* behavior = document_.blockBehavior();
    if (behavior == nullptr || behavior->looks.empty()) {
        say(behavior == nullptr ? tl("Works while a block is edited: open one with BEDIT.")
                                : tl("The block has no looks yet: add them with BVSTATE."));
        return;
    }
    const auto ids = canvasWidget_->selectedEntityIds();
    canvasWidget_->cancelActiveTool();
    if (ids.empty()) {
        say(tl("Select the objects first. Those of other looks can be seen with BVMODE."));
        return;
    }
    const auto look = document_.shownLook();
    if (look == 0 && !shown) {
        say(tl("Choose the look first: here all of them are shown."));
        return;
    }
    if (auto change = core::commands::showInLooks(document_, ids, look != 0 ? look : behavior->looks.bits(), shown)) {
        undoStack_.executeAndPush(std::move(change), document_);
    }
    say(shown ? tl("Objects shown in the look: %1.").arg(ids.size()) : tl("Objects hidden in the look: %1.").arg(ids.size()));
    if (!shown && !document_.othersShown()) {
        canvasWidget_->clearSelection();
    }
}

void MainWindow::toggleOtherLooks() {
    if (document_.blockBehavior() == nullptr) {
        appendHistory(tl("BVMODE Works while a block is edited: open one with BEDIT."));
        return;
    }
    document_.setOthersShown(!document_.othersShown());
    canvasWidget_->clearSelection();
    canvasWidget_->update();
    appendHistory(document_.othersShown() ? tl("BVMODE Objects of other looks are shown faded.")
                                          : tl("BVMODE Objects of other looks are not shown."));
}

} // namespace pongocad::ui
