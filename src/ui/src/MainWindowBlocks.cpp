// MainWindow: the block manager and the block editor.
//
// While a block is edited its contents take the place of document_ and
// undoStack_, so every tool, panel and list works on them. The drawing waits
// untouched in blockEdit_ and gets the result as one undo step.

#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/Theme.hpp>

#include <microcad/core/model/References.hpp>

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/ui/BlockChoiceDialog.hpp>
#include <microcad/ui/BlockManagerDialog.hpp>
#include <microcad/ui/PurgeDialog.hpp>
#include <microcad/ui/BlockParametersDialog.hpp>
#include <microcad/ui/CanvasWidget.hpp>

#include <QAbstractButton>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>

#include <algorithm>
#include <type_traits>
#include <utility>

#include <microcad/ui/DrawingDraft.hpp>
#include "ModelPanes.hpp"
#include "Translated.hpp"

namespace microcad::ui {

void MainWindow::registerBlockCommands() {
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        commandHandlers_.insert_or_assign(std::string{name}, std::move(handler));
    };
    on("BLOCKS", [this] { openBlockManager(); });
    on("PURGE", [this] { purgeDrawing(); });
    on("BEDIT", [this] { editSelectedBlock(); });
    on("BSAVE", [this] {
        if (!blockEdit_) {
            appendHistory(tl("BSAVE No block is being edited."));
        } else if (applyBlockEdit()) {
            appendHistory(tl("BSAVE Block “%1” saved in the drawing.").arg(QString::fromStdString(blockEdit_->name)));
        }
    });
    on("BPARAMETER", [this] { canvasWidget_->startDrawTool(tools::ToolKind::BlockLength); });
    on("BACTION", [this] { canvasWidget_->startDrawTool(tools::ToolKind::BlockStretch); });
    on("GEOMCONSTRAINT", [this] { canvasWidget_->startDrawTool(tools::ToolKind::Constraint); });
    on("DIMCONSTRAINT", [this] { canvasWidget_->startDrawTool(tools::ToolKind::DimensionalConstraint); });
    on("AUTOCONSTRAIN", [this] { canvasWidget_->startDrawTool(tools::ToolKind::AutoConstrain); });
    on("DELCONSTRAINT", [this] { canvasWidget_->startDrawTool(tools::ToolKind::RemoveConstraints); });
    on("CONSTRAINTBAR", [this] {
        canvasWidget_->setConstraintsShown(!canvasWidget_->constraintsShown());
        appendHistory(canvasWidget_->constraintsShown() ? tl("CONSTRAINTBAR Constraints and their dimensions are shown.")
                                                        : tl("CONSTRAINTBAR Constraints and their dimensions are hidden. They still hold."));
    });
    on("BLOCKPARAMETERS", [this] { editBlockParameters(); });
    on("PARAMETERS", [this] { editParameters(); });
    on("BLOOKUPTABLE", [this] { editBlockChoice(); });
    on("BVSTATE", [this] { editBlockLooks(); });
    on("BVSHOW", [this] { showSelectedInLook(true); });
    on("BVHIDE", [this] { showSelectedInLook(false); });
    on("BLISTGRIP", [this] { canvasWidget_->startDrawTool(tools::ToolKind::BlockListGrip); });
    on("BVMODE", [this] { toggleOtherLooks(); });
    on("BCLOSE", [this] {
        if (!blockEdit_) {
            appendHistory(tl("BCLOSE No block is being edited."));
        } else {
            (void)closeBlockEditor();
        }
    });
}

void MainWindow::addConstraintKinds(QMenu& menu) {
    using Tie = core::model::ConstraintKind;
    menu.setToolTipsVisible(true);
    const auto tie = [&](const QString& item, const QString& what, const char* its, Tie kind) {
        auto* action = menu.addAction(item, this, [this, kind] { canvasWidget_->startTool(tools::makeConstraintTool(kind)); });
        action->setObjectName(QLatin1String{its});
        action->setToolTip(what);
    };
    tie(tl("Coincident"), tl("A point lies on another point or on a line"), "tieCoincident", Tie::Coincident);
    tie(tl("Horizontal"), tl("A line stays level"), "tieHorizontal", Tie::Horizontal);
    tie(tl("Vertical"), tl("A line stays upright"), "tieVertical", Tie::Vertical);
    tie(tl("Parallel"), tl("Two lines go the same way"), "tieParallel", Tie::Parallel);
    tie(tl("Perpendicular"), tl("Two lines meet at a right angle"), "tiePerpendicular", Tie::Perpendicular);
    tie(tl("Collinear"), tl("Two lines lie on one straight line"), "tieCollinear", Tie::Collinear);
    tie(tl("Tangent"), tl("A line or a curve touches a curve"), "tieTangent", Tie::Tangent);
    tie(tl("Concentric"), tl("Circles and arcs have one centre"), "tieConcentric", Tie::Concentric);
    tie(tl("Equal"), tl("Lines of one length, or circles of one radius"), "tieEqual", Tie::Equal);
    tie(tl("Fixed Point"), tl("A point that never moves; the rest goes away from it"), "tieFixed", Tie::Fixed);
}

QWidget* MainWindow::createBlockEditBar(QWidget* parent) {
    blockEditBar_ = new QFrame{parent};
    blockEditBar_->setObjectName(QStringLiteral("blockEditBar"));
    blockEditBar_->setStyleSheet(Theme::css(QStringLiteral(
        "#blockEditBar { background-color: #25324d; border: none; border-bottom: 1px solid #3574f0; }"
        "#blockEditBar QLabel { color: #dfe1e5; }"
    )));
    auto* row = new QHBoxLayout{blockEditBar_};
    row->setContentsMargins(12, 5, 8, 5);
    blockEditLabel_ = new QLabel{blockEditBar_};
    blockEditLabel_->setTextFormat(Qt::PlainText);
    blockEditLabel_->setToolTip(tl("The base point is at 0,0."));
    row->addWidget(blockEditLabel_, 1);
    const auto command = [&](const QString& text, const QString& hint, const char* name) {
        auto* button = new QPushButton{text, blockEditBar_};
        button->setObjectName(QLatin1String{name});
        button->setToolTip(hint);
        button->setFocusPolicy(Qt::NoFocus);
        connect(button, &QPushButton::clicked, this, [this, name = std::string{name}] { commandHandlers_.at(name)(); });
        row->addWidget(button);
    };
    // Each kind of its own starts its tool at once, without asking for it.
    const auto tools = [&](const QString& text, const QString& hint, const char* name) {
        auto* button = new QPushButton{text, blockEditBar_};
        button->setObjectName(QLatin1String{name});
        button->setToolTip(hint);
        button->setFocusPolicy(Qt::NoFocus);
        auto* menu = new QMenu{button};
        menu->setToolTipsVisible(true);
        button->setMenu(menu);
        row->addWidget(button);
        return [this, menu](const QString& item, const QString& what, const char* its, auto kind) {
            auto* action = menu->addAction(item, this, [this, kind] {
                if constexpr (std::is_same_v<std::remove_const_t<decltype(kind)>, core::model::MeasureKind>) {
                    canvasWidget_->startTool(tools::makeMeasureTool(kind));
                } else {
                    canvasWidget_->startDrawTool(kind);
                }
            });
            action->setObjectName(QLatin1String{its});
            action->setToolTip(what);
        };
    };
    const auto parameter = tools(tl("Add Parameter"), tl("What every insert of the block can have of its own"), "addBlockParameter");
    parameter(tl("Length"), tl("An end that is pulled, e.g. the width of a window"), "addLength", tools::ToolKind::BlockLength);
    parameter(tl("Width and height"), tl("A corner that is pulled, e.g. of a table or a car park"), "addSize", tools::ToolKind::BlockSize);
    parameter(tl("Length and angle"), tl("An end that is pulled in any direction, e.g. of a leader"), "addPolar", tools::ToolKind::BlockPolar);
    parameter(tl("Rotation"), tl("Objects that turn around a point, e.g. the leaf of a door"), "addTurn", tools::ToolKind::BlockTurn);
    parameter(tl("Mirror image"), tl("One click makes a left door a right one"), "addFlip", tools::ToolKind::BlockFlip);
    parameter(tl("Displacement"), tl("Objects that can be put elsewhere, e.g. a label by its symbol"), "addPlace", tools::ToolKind::BlockPlace);
    parameter(tl("Alignment"), tl("The block turns to the line it is put on, e.g. a door to a wall"), "addAlignment", tools::ToolKind::BlockAlign);
    const auto action = tools(tl("Add Action"), tl("What changes with a parameter"), "addBlockAction");
    action(tl("Stretch"), tl("Moves the points in a frame when the length changes"), "addStretch", tools::ToolKind::BlockStretch);
    action(tl("Move"), tl("Moves whole objects when the length changes"), "addMove", tools::ToolKind::BlockMove);
    action(tl("Array"), tl("Adds copies when the length grows, e.g. balusters"), "addArray", tools::ToolKind::BlockArray);
    action(tl("Scaling"), tl("Whole objects grow with the length, e.g. the arc of a door"), "addScale", tools::ToolKind::BlockScale);
    const auto tie = tools(tl("Add Constraint"), tl("What always holds between the objects, whatever their dimensions"), "addConstraint");
    tie(tl("Automatic"), tl("Finds joined ends, level lines, right angles and tangents of the selected objects"), "tieAll", tools::ToolKind::AutoConstrain);
    addConstraintKinds(*blockEditBar_->findChild<QPushButton*>(QStringLiteral("addConstraint"))->menu());
    tie(tl("Remove from Selected"), tl("Removes the constraints and dimensions of the selected objects"), "untie", tools::ToolKind::RemoveConstraints);
    using Measure = core::model::MeasureKind;
    const auto size = tools(tl("Add Dimension"), tl("A value of each insert that the objects fit themselves to"), "addDimension");
    size(tl("Aligned"), tl("The length of a line, or a distance of two points or of a point from a line"), "sizeAligned", Measure::Distance);
    size(tl("Horizontal"), tl("A distance measured level"), "sizeHorizontal", Measure::Horizontal);
    size(tl("Vertical"), tl("A distance measured upright"), "sizeVertical", Measure::Vertical);
    size(tl("Angle"), tl("Between two lines"), "sizeAngle", Measure::Angle);
    size(tl("Radius"), tl("Of a circle or an arc"), "sizeRadius", Measure::Radius);
    size(tl("Diameter"), tl("Of a circle or an arc"), "sizeDiameter", Measure::Diameter);
    command(tl("Parameters..."), tl("Names, formulas, limits, steps and sizes of the parameters"), "BLOCKPARAMETERS");
    command(tl("Table of Properties..."), tl("Ready sets of values to choose from, e.g. 90 × 200, with descriptions"), "BLOOKUPTABLE");
    addBlockLookControls(*row);
    row->addSpacing(16);
    auto* save = new QPushButton{tl("Save and Close"), blockEditBar_};
    save->setObjectName(QStringLiteral("saveBlockEdit"));
    auto* discard = new QPushButton{tl("Close Without Saving"), blockEditBar_};
    discard->setObjectName(QStringLiteral("discardBlockEdit"));
    for (auto* button : {save, discard}) {
        button->setFocusPolicy(Qt::NoFocus); // typing goes to the drawing
        row->addWidget(button);
    }
    connect(save, &QPushButton::clicked, this, [this] {
        if (applyBlockEdit()) {
            leaveBlockEditor();
        }
    });
    connect(discard, &QPushButton::clicked, this, [this] { leaveBlockEditor(); });
    showBlockEditBar();
    return blockEditBar_;
}

void MainWindow::purgeDrawing() {
    if (blockEdit_) {
        appendHistory(tl("PURGE Close the block editor first."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    PurgeDialog dialog{document_, this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto going = core::commands::removableItems(document_, dialog.chosen());
    if (auto change = core::commands::removeItems(document_, going)) {
        undoStack_.executeAndPush(std::move(change), document_);
        appendHistory(tl("PURGE Deleted unused items: %1. UNDO brings them back.").arg(going.count()));
    }
}

void MainWindow::openBlockManager() {
    if (!canvasWidget_) {
        return;
    }
    if (blockEdit_) {
        appendHistory(tl("BLOCKS Close the block editor first."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    BlockManagerDialog dialog{
        document_,
        [this](const core::model::BlockPtr& block, const QSize& size) {
            return canvasWidget_->blockPreview(block, size, devicePixelRatioF());
        },
        [this](std::unique_ptr<core::commands::Command> change) {
            undoStack_.executeAndPush(std::move(change), document_);
        },
        this
    };
    dialog.exec();
    if (dialog.next() == BlockManagerDialog::Next::Edit) {
        editBlock(dialog.chosenBlock());
    } else if (dialog.next() == BlockManagerDialog::Next::Insert) {
        canvasWidget_->toolSettings().insertBlock = dialog.chosenBlock();
        startInsertingBlock();
    }
}

void MainWindow::editSelectedBlock() {
    if (!canvasWidget_) {
        return;
    }
    const auto selection = canvasWidget_->selectedEntityIds();
    const auto* entity = selection.size() == 1 ? document_.findEntity(selection.front()) : nullptr;
    const auto* insert = entity != nullptr ? std::get_if<core::model::Insert>(&entity->geometry) : nullptr;
    if (insert != nullptr) {
        editBlock(insert->blockName());
    } else {
        openBlockManager();
    }
}

void MainWindow::showBlockEditBar() {
    if (blockEditBar_ == nullptr) {
        return;
    }
    blockEditBar_->setVisible(blockEdit_.has_value());
    if (blockEdit_) {
        blockEditLabel_->setText(
            tl("You are editing block “%1”.").arg(QString::fromStdString(blockEdit_->name))
        );
    }
    refreshBlockLooks();
}

void MainWindow::openMakeBlockDialog(const std::optional<BlockForm>& draft) {
    if (!canvasWidget_) {
        return;
    }
    BlockForm form;
    if (draft) {
        form = *draft;
    } else {
        if (canvasWidget_->activeDrawTool() != ActiveDrawTool::None) {
            canvasWidget_->cancelActiveTool();
        }
        const auto selected = canvasWidget_->selectedEntityIds();
        form.request.objects.assign(selected.begin(), selected.end());
        form.request.traits.insertUnit = document_.units().insertUnit;
    }
    MakeBlockDialog dialog{
        document_, std::move(form),
        [this](const core::model::BlockPtr& block, const QSize& size) {
            return canvasWidget_->blockPreview(block, size, devicePixelRatioF());
        },
        blockEdit_.has_value(), this
    };
    switch (dialog.exec()) {
        case MakeBlockDialog::kPickPoint:
            pickForBlock(tools::ToolKind::PickPoint, dialog.form(), false);
            break;
        case MakeBlockDialog::kPickObjects:
            pickForBlock(tools::ToolKind::PickObjects, dialog.form(), false);
            break;
        case QDialog::Accepted:
            makeBlock(dialog.form());
            break;
        default:
            break;
    }
}

void MainWindow::pickForBlock(tools::ToolKind kind, BlockForm form, bool accepted) {
    auto& settings = canvasWidget_->toolSettings();
    settings.pickedPoint.reset();
    settings.objectsPicked = false;
    settings.pickPrompt = "BLOCK Specify the base point:";
    blockDraft_ = BlockDraft{std::move(form), accepted};
    if (kind == tools::ToolKind::PickObjects) {
        canvasWidget_->clearSelection();
    }
    canvasWidget_->startDrawTool(kind);
}

void MainWindow::blockPickEnded(tools::ToolKind kind) {
    const bool point = kind == tools::ToolKind::PickPoint;
    if (!blockDraft_ || (!point && kind != tools::ToolKind::PickObjects)) {
        return;
    }
    auto [form, accepted] = *std::exchange(blockDraft_, std::nullopt);
    const auto& settings = canvasWidget_->toolSettings();
    const bool picked = point ? settings.pickedPoint.has_value() : settings.objectsPicked;
    if (picked && point) {
        form.request.base = *settings.pickedPoint;
        form.pickBase = form.pickBase && !accepted;
    } else if (picked) {
        const auto selected = canvasWidget_->selectedEntityIds();
        form.request.objects.assign(selected.begin(), selected.end());
        form.pickObjects = form.pickObjects && !accepted;
    }
    if (accepted && !picked) {
        appendHistory(tl("BLOCK Canceled, no block was created."));
        return;
    }
    // Not from within the click that ended the tool.
    QMetaObject::invokeMethod(this, [this, form, accepted] {
        if (accepted) {
            makeBlock(form);
        } else {
            openMakeBlockDialog(form);
        }
    }, Qt::QueuedConnection);
}

void MainWindow::makeBlock(BlockForm form) {
    if (form.pickBase || form.pickObjects) {
        pickForBlock(form.pickBase ? tools::ToolKind::PickPoint : tools::ToolKind::PickObjects, std::move(form), true);
        return;
    }
    auto change = core::commands::makeBlockCommand(document_, form.request);
    if (!change) {
        appendHistory(tl("BLOCK %1").arg(tl(change.error())));
        return;
    }
    undoStack_.executeAndPush(std::move(*change), document_);
    canvasWidget_->toolSettings().insertBlock = form.request.name;
    canvasWidget_->clearSelection();
    const auto block = document_.findBlock(form.request.name);
    appendHistory(tl("BLOCK Block “%1” created (objects: %2). INSERT places it again.%3")
                      .arg(QString::fromStdString(form.request.name))
                      .arg(block->entities.size())
                      .arg(core::model::attributesOf(*block).empty()
                               ? QString{}
                               : tl(" Attribute values can be changed in the Properties panel.")));
    if (form.openEditor) {
        editBlock(form.request.name);
    }
}

void MainWindow::editBlock(std::string name) {
    if (blockEdit_) {
        appendHistory(tl("BEDIT Close the editor of block “%1” first.").arg(QString::fromStdString(blockEdit_->name)));
        return;
    }
    const auto block = document_.findBlock(name);
    if (!block || !canvasWidget_) {
        return;
    }
    if (core::model::isReference(*block)) {
        appendHistory(tl(
            "BEDIT “%1” is an underlay from a file. Open that file from EXTERNALREFERENCES (XR).").arg(QString::fromStdString(name)));
        return;
    }
    canvasWidget_->leaveSheetView();
    canvasWidget_->cancelActiveTool();
    auto contents = core::commands::blockContents(document_, *block);
    contents.setProject(document_.project()); // the same colours
    auto draft = chatDraft_->take();
    blockEdit_.emplace(BlockEdit{
        block->name, std::exchange(document_, std::move(contents)), std::exchange(undoStack_, {}), 0,
        canvasWidget_->viewport(), modelPanes_->take(), std::exchange(canvasWidget_->toolSettings().layerIsolation, {}),
        std::move(draft)
    });
    blockEdit_->savedRevision = document_.revision();
    undoStack_.setChangeListener([this] { onDocumentChanged(); });
    showBlockEditBar();
    canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
    canvasWidget_->turnView({}); // a block is edited in its own directions
    canvasWidget_->zoomExtents();
    layerHistory_.clear(); // that of the drawing
    switchToDrawingTab(activeDocTabIndex_);
    onDocumentChanged();
    appendHistory(tl("BEDIT Change the content, then BSAVE (BS) and BCLOSE (BC)."));
}

void MainWindow::editBlockParameters() {
    const auto* behavior = document_.blockBehavior();
    if (behavior == nullptr || (behavior->parameters.empty() && !behavior->alignment)) {
        appendHistory(behavior == nullptr ? tl("BLOCKPARAMETERS Works while a block is edited: open one with BEDIT.")
                                          : tl("BLOCKPARAMETERS The block has no parameter yet: add one with BPARAMETER."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    BlockParametersDialog dialog{*behavior, this};
    while (dialog.exec() == QDialog::Accepted) {
        if (dialog.values().empty()) {
            setBlockBehavior(dialog.behavior(), "BLOCKPARAMETERS");
            return;
        }
        if (auto change = core::commands::tieBlock(document_, dialog.behavior(), dialog.values(), {}, "BLOCKPARAMETERS")) {
            undoStack_.executeAndPush(std::move(*change), document_);
            return;
        } else {
            dialog.showError(tl(change.error().c_str())); // what has been typed can still be corrected
        }
    }
}

void MainWindow::editParameters() {
    if (document_.blockBehavior() != nullptr) {
        editBlockParameters();
        return;
    }
    canvasWidget_->cancelActiveTool();
    BlockParametersDialog dialog{document_.ties(), this, BlockParametersDialog::Of::Drawing};
    const auto apply = [&] {
        if (dialog.values().empty()) {
            setBlockBehavior(dialog.behavior(), "PARAMETERS");
            return true;
        }
        auto change = core::commands::tieBlock(document_, dialog.behavior(), dialog.values(), {}, "PARAMETERS");
        if (!change) {
            dialog.showError(tl(change.error().c_str())); // what has been typed can still be corrected
            return false;
        }
        undoStack_.executeAndPush(std::move(*change), document_);
        return true;
    };
    connect(&dialog, &BlockParametersDialog::applyRequested, this, [&] {
        if (apply()) {
            dialog.reload(document_.ties());
        }
    });
    while (dialog.exec() == QDialog::Accepted && !apply()) {
    }
}

void MainWindow::editBlockChoice() {
    const auto* behavior = document_.blockBehavior();
    if (behavior == nullptr || !BlockChoiceDialog::canSet(*behavior)) {
        appendHistory(behavior == nullptr ? tl("BLOOKUPTABLE Works while a block is edited: open one with BEDIT.")
                                          : tl("BLOOKUPTABLE The block has nothing a table could set yet: add a parameter with BPARAMETER."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    BlockChoiceDialog dialog{*behavior, this};
    if (dialog.exec() == QDialog::Accepted) {
        setBlockBehavior(dialog.behavior(), "BLOOKUPTABLE");
    }
}

void MainWindow::setBlockBehavior(const core::model::BlockBehavior& behavior, const char* command) {
    if (behavior != document_.ties()) {
        undoStack_.executeAndPush(std::make_unique<core::commands::SetBlockBehaviorCommand>(behavior, command), document_);
    }
}

bool MainWindow::isBlockEditModified() const noexcept {
    return blockEdit_ && document_.revision() != blockEdit_->savedRevision;
}

bool MainWindow::applyBlockEdit() {
    if (!isBlockEditModified()) {
        return true;
    }
    canvasWidget_->cancelActiveTool();
    auto change = core::commands::applyBlockContents(blockEdit_->drawing, document_, blockEdit_->name);
    if (!change) {
        QMessageBox::warning(this, tl("Block Editor"), tl(change.error()));
        return false;
    }
    blockEdit_->undo.executeAndPush(std::move(*change), blockEdit_->drawing);
    blockEdit_->savedRevision = document_.revision();
    updateDocumentTitle();
    return true;
}

void MainWindow::leaveBlockEditor() {
    if (!blockEdit_) {
        return;
    }
    canvasWidget_->cancelActiveTool();
    document_ = std::move(blockEdit_->drawing);
    undoStack_ = std::move(blockEdit_->undo);
    canvasWidget_->toolSettings().layerIsolation = std::move(blockEdit_->layerIsolation);
    const auto viewport = blockEdit_->viewport;
    auto division = std::move(blockEdit_->division);
    const QString name = QString::fromStdString(blockEdit_->name);
    auto draft = std::move(blockEdit_->chatDraft);
    blockEdit_.reset();
    showBlockEditBar();
    canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
    chatDraft_->restore(std::move(draft));
    modelPanes_->set(std::move(division));
    canvasWidget_->setViewport(viewport);
    layerHistory_.clear();
    onDocumentChanged();
    appendHistory(tl("Editor of block “%1” closed.").arg(name));
}

bool MainWindow::closeBlockEditor() {
    if (!blockEdit_) {
        return true;
    }
    if (isBlockEditModified()) {
        QMessageBox box{this};
        box.setIcon(QMessageBox::Warning);
        box.setWindowTitle(tl("Block Editor"));
        box.setText(tl("Save changes to block “%1”?").arg(QString::fromStdString(blockEdit_->name)));
        auto* save = box.addButton(tl("Save"), QMessageBox::AcceptRole);
        auto* discard = box.addButton(tl("Don't Save"), QMessageBox::DestructiveRole);
        box.addButton(tl("Cancel"), QMessageBox::RejectRole);
        box.setDefaultButton(save);
        box.exec();
        if (box.clickedButton() == save) {
            if (!applyBlockEdit()) {
                return false;
            }
        } else if (box.clickedButton() != static_cast<QAbstractButton*>(discard)) {
            return false;
        }
    }
    leaveBlockEditor();
    return true;
}

} // namespace microcad::ui
