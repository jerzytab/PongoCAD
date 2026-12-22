// MainWindow: the block manager and the block editor.
//
// While a block is edited its contents take the place of document_ and
// undoStack_, so every tool, panel and list works on them. The drawing waits
// untouched in blockEdit_ and gets the result as one undo step.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/core/model/References.hpp>

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/ui/BlockManagerDialog.hpp>
#include <microcad/ui/CanvasWidget.hpp>

#include <QAbstractButton>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>

#include <utility>

namespace microcad::ui {

void MainWindow::registerBlockCommands() {
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        commandHandlers_.insert_or_assign(std::string{name}, std::move(handler));
    };
    on("BLOKI", [this] { openBlockManager(); });
    on("EDYTORBLOKU", [this] { editSelectedBlock(); });
    on("ZAPISZBLOK", [this] {
        if (!blockEdit_) {
            appendHistory(QStringLiteral("ZAPISZBLOK Żaden blok nie jest teraz edytowany."));
        } else if (applyBlockEdit()) {
            appendHistory(QStringLiteral("ZAPISZBLOK Zapisano blok „%1” w rysunku.").arg(QString::fromStdString(blockEdit_->name)));
        }
    });
    on("ZAMKNIJBLOK", [this] {
        if (!blockEdit_) {
            appendHistory(QStringLiteral("ZAMKNIJBLOK Żaden blok nie jest teraz edytowany."));
        } else {
            (void)closeBlockEditor();
        }
    });
}

QWidget* MainWindow::createBlockEditBar(QWidget* parent) {
    blockEditBar_ = new QFrame{parent};
    blockEditBar_->setObjectName(QStringLiteral("blockEditBar"));
    blockEditBar_->setStyleSheet(QStringLiteral(
        "#blockEditBar { background-color: #25324d; border: none; border-bottom: 1px solid #3574f0; }"
        "#blockEditBar QLabel { color: #dfe1e5; }"
    ));
    auto* row = new QHBoxLayout{blockEditBar_};
    row->setContentsMargins(12, 5, 8, 5);
    blockEditLabel_ = new QLabel{blockEditBar_};
    blockEditLabel_->setTextFormat(Qt::PlainText);
    row->addWidget(blockEditLabel_, 1);
    auto* save = new QPushButton{QStringLiteral("Zapisz i zamknij"), blockEditBar_};
    save->setObjectName(QStringLiteral("saveBlockEdit"));
    auto* discard = new QPushButton{QStringLiteral("Zamknij bez zapisywania"), blockEditBar_};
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

void MainWindow::openBlockManager() {
    if (!canvasWidget_) {
        return;
    }
    if (blockEdit_) {
        appendHistory(QStringLiteral("BLOKI Najpierw zamknij edytor bloku."));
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
            QStringLiteral("Edytujesz blok „%1”. Punkt bazowy leży w 0,0.").arg(QString::fromStdString(blockEdit_->name))
        );
    }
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
    settings.pickPrompt = "BLOK Określ punkt bazowy:";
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
        appendHistory(QStringLiteral("BLOK Przerwano, blok nie powstał."));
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
        appendHistory(QStringLiteral("BLOK %1").arg(QString::fromStdString(change.error())));
        return;
    }
    undoStack_.executeAndPush(std::move(*change), document_);
    canvasWidget_->toolSettings().insertBlock = form.request.name;
    canvasWidget_->clearSelection();
    const auto block = document_.findBlock(form.request.name);
    appendHistory(QStringLiteral("BLOK Utworzono blok „%1” (obiektów: %2). WSTAW wstawia go ponownie.%3")
                      .arg(QString::fromStdString(form.request.name))
                      .arg(block->entities.size())
                      .arg(core::model::attributesOf(*block).empty()
                               ? QString{}
                               : QStringLiteral(" Wartości atrybutów zmienisz w panelu Właściwości.")));
    if (form.openEditor) {
        editBlock(form.request.name);
    }
}

void MainWindow::editBlock(std::string name) {
    if (blockEdit_) {
        appendHistory(QStringLiteral("EDYTORBLOKU Najpierw zamknij edycję bloku „%1”.").arg(QString::fromStdString(blockEdit_->name)));
        return;
    }
    const auto block = document_.findBlock(name);
    if (!block || !canvasWidget_) {
        return;
    }
    if (core::model::isReference(*block)) {
        appendHistory(QStringLiteral("EDYTORBLOKU „%1” to podkład z pliku. Otwórz ten plik w oknie ODNOŚNIKI (XR).").arg(QString::fromStdString(name)));
        return;
    }
    canvasWidget_->leaveSheetView();
    canvasWidget_->cancelActiveTool();
    auto contents = core::commands::blockContents(document_, *block);
    contents.setProject(document_.project()); // the same colours
    blockEdit_.emplace(BlockEdit{
        block->name, std::exchange(document_, std::move(contents)), std::exchange(undoStack_, {}), 0,
        canvasWidget_->viewport(), std::exchange(canvasWidget_->toolSettings().layerIsolation, {})
    });
    blockEdit_->savedRevision = document_.revision();
    undoStack_.setChangeListener([this] { onDocumentChanged(); });
    showBlockEditBar();
    canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
    canvasWidget_->zoomExtents();
    layerHistory_.clear(); // that of the drawing
    switchToDrawingTab(activeDocTabIndex_);
    onDocumentChanged();
    appendHistory(QStringLiteral("EDYTORBLOKU Zmień zawartość, potem ZAPISZBLOK (BS) i ZAMKNIJBLOK (BC)."));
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
        QMessageBox::warning(this, QStringLiteral("Edytor bloku"), QString::fromStdString(change.error()));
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
    const QString name = QString::fromStdString(blockEdit_->name);
    blockEdit_.reset();
    showBlockEditBar();
    canvasWidget_->setDocumentAndUndoStack(&document_, &undoStack_);
    canvasWidget_->setViewport(viewport);
    layerHistory_.clear();
    onDocumentChanged();
    appendHistory(QStringLiteral("Zamknięto edytor bloku „%1”.").arg(name));
}

bool MainWindow::closeBlockEditor() {
    if (!blockEdit_) {
        return true;
    }
    if (isBlockEditModified()) {
        QMessageBox box{this};
        box.setIcon(QMessageBox::Warning);
        box.setWindowTitle(QStringLiteral("Edytor bloku"));
        box.setText(QStringLiteral("Zapisać zmiany w bloku „%1”?").arg(QString::fromStdString(blockEdit_->name)));
        auto* save = box.addButton(QStringLiteral("Zapisz"), QMessageBox::AcceptRole);
        auto* discard = box.addButton(QStringLiteral("Nie zapisuj"), QMessageBox::DestructiveRole);
        box.addButton(QStringLiteral("Anuluj"), QMessageBox::RejectRole);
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
