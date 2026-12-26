// WBLOCK: a block or some of the objects as a drawing file of their own.

#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/core/model/References.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>
#include <utility>

namespace pongocad::ui {

namespace commands = core::commands;
namespace model = core::model;

namespace {

/// The name of the chosen block; empty: objects; nullopt: given up.
std::optional<QString> askWhatToWrite(const model::Document& document, const QString& suggested, std::size_t selected, QWidget* parent) {
    QStringList names;
    for (const auto& block : document.blocks()) {
        if (!block->name.starts_with('*') && !model::isReference(*block)) {
            names << QString::fromStdString(block->name);
        }
    }
    if (names.isEmpty()) {
        return QString{};
    }
    names.sort(Qt::CaseInsensitive);
    QDialog dialog{parent};
    dialog.setWindowTitle(tl("Write to File"));
    auto* layout = new QVBoxLayout{&dialog};
    auto* ofBlock = new QRadioButton{tl("A block:"), &dialog};
    ofBlock->setObjectName(QStringLiteral("writeBlock"));
    auto* list = new QComboBox{&dialog};
    list->setObjectName(QStringLiteral("writtenBlock"));
    list->addItems(names);
    auto* ofObjects = new QRadioButton{
        selected > 0 ? tl("The selected objects (%1)").arg(selected) : tl("Objects that I will point at"), &dialog
    };
    ofObjects->setObjectName(QStringLiteral("writeObjects"));
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    layout->addWidget(ofBlock);
    layout->addWidget(list);
    layout->addWidget(ofObjects);
    layout->addWidget(buttons);
    QObject::connect(ofBlock, &QRadioButton::toggled, list, &QWidget::setEnabled);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    const auto at = static_cast<int>(names.indexOf(suggested));
    list->setCurrentIndex(std::max(at, 0));
    const bool objects = selected > 0 && at < 0;
    list->setEnabled(!objects);
    (objects ? ofObjects : ofBlock)->setChecked(true);
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }
    return ofObjects->isChecked() ? QString{} : list->currentText();
}

} // namespace

void MainWindow::openWriteBlock() {
    canvasWidget_->finishTextEditing();
    if (canvasWidget_->activeDrawTool() != ActiveDrawTool::None) { // otherwise it would drop the selection
        canvasWidget_->cancelActiveTool();
    }
    const auto selected = canvasWidget_->selectedEntityIds();
    QString suggested;
    if (selected.size() == 1) {
        const auto* entity = document_.findEntity(selected.front());
        if (const auto* insert = entity != nullptr ? std::get_if<model::Insert>(&entity->geometry) : nullptr) {
            suggested = QString::fromStdString(insert->blockName());
        }
    }
    const auto name = askWhatToWrite(document_, suggested, selected.size(), this);
    if (!name) {
        return;
    }
    if (const auto block = name->isEmpty() ? nullptr : document_.findBlock(name->toStdString())) {
        const auto contents = commands::blockContents(document_, *block);
        std::vector<model::EntityId> ids;
        std::ranges::transform(contents.entities(), std::back_inserter(ids), &model::Entity::id);
        writeObjects(contents, ids, {}, *name);
        return;
    }
    withSelected([this] {
        const auto chosen = canvasWidget_->selectedEntityIds();
        withPoint("WBLOCK Specify the base point, which becomes 0,0 of the file:", [this, ids = std::vector(chosen.begin(), chosen.end())](const auto& base) {
            writeObjects(document_, ids, base, {});
        });
    });
}

void MainWindow::withPoint(tools::Message prompt, std::function<void(const core::geometry::Vec2&)> action) {
    auto& settings = canvasWidget_->toolSettings();
    settings.pickedPoint.reset();
    settings.pickPrompt = std::move(prompt);
    pointAction_ = std::move(action);
    canvasWidget_->startDrawTool(tools::ToolKind::PickPoint);
}

void MainWindow::pointPicked(tools::ToolKind kind) {
    if (!pointAction_ || kind != tools::ToolKind::PickPoint) {
        return;
    }
    auto action = std::exchange(pointAction_, {});
    if (const auto point = canvasWidget_->toolSettings().pickedPoint) {
        // Not from within the click that ended the tool.
        QMetaObject::invokeMethod(this, [action = std::move(action), point = *point] { action(point); }, Qt::QueuedConnection);
    }
}

void MainWindow::writeObjects(
    const model::Document& from, std::span<const model::EntityId> ids, const core::geometry::Vec2& base, const QString& name
) {
    auto objects = commands::movedObjects(commands::copyOfObjects(from, ids), core::geometry::Vec2{} - base);
    if (objects.entityCount() == 0) {
        appendHistory(tl("WBLOCK There is nothing to write: viewports stay on their sheet."));
        return;
    }
    auto lines = objects.lineSettings();
    lines.linetypeScale = from.lineSettings().linetypeScale;
    objects.setLineSettings(lines);

    QString filter = nativeFilter();
    QString path = QFileDialog::getSaveFileName(
        this, tl("Write to File"), QDir{startFolder()}.filePath((name.isEmpty() ? tl("New block") : name) + QStringLiteral(".pongo")),
        nativeFilter() + QStringLiteral(";;") + dxfFilter(), &filter
    );
    if (path.isEmpty()) {
        return;
    }
    if (!formatForPath(toPath(path))) {
        path += filter == dxfFilter() ? QStringLiteral(".dxf") : QStringLiteral(".pongo");
    }
    const QString shown = QDir::toNativeSeparators(path);
    if (findOpenDrawing(toPath(path)) >= 0) {
        QMessageBox::warning(this, tl("Write to File"), tl("%1\n\nThis file is open in PongoCAD. Choose another name.").arg(shown));
        return;
    }
    if (const auto saved = ui::saveDrawing(objects, toPath(path)); !saved) {
        QMessageBox::warning(this, tl("Write to File"), QStringLiteral("%1\n\n%2").arg(shown, saved.error()));
        return;
    }
    rememberFolder(path);
    canvasWidget_->clearSelection();
    appendHistory(tl("WBLOCK Objects written: %1. File: %2").arg(objects.entityCount()).arg(shown));
}

} // namespace pongocad::ui
