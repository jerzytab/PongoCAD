// Layout tabs, page setup and printing.

#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/PageSetupDialog.hpp>
#include <pongocad/ui/Plot.hpp>
#include <pongocad/ui/PlotDialog.hpp>
#include <pongocad/ui/Theme.hpp>

#include "LayoutTabButton.hpp"
#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPrinter>
#include <QToolButton>

#include <algorithm>
#include <utility>
#include <vector>

namespace pongocad::ui {

void MainWindow::registerLayoutCommands() {
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        commandHandlers_.insert_or_assign(std::string{name}, std::move(handler));
    };
    on("LAYOUT", [this] { addLayout(); });
    on("PAGESETUP", [this] { openPageSetup(); });
    on("PRINT", [this] { plot(false); });
    on("PREVIEW", [this] { plot(false); }); // the dialog is the preview
    on("EXPORTPDF", [this] { plot(true); });
    on("PUBLISH", [this] { askForPublishing(); });
    on("MSPACE", [this] { openSheetView(); });
    on("PSPACE", [this] { closeSheetView(); });
    on("SELECTLAYOUTS", [this] { selectAllLayouts(); });
}

const core::model::Layout* MainWindow::currentLayout() const {
    return document_.findLayout(document_.currentSpace());
}

void MainWindow::openSheetView() {
    if (canvasWidget_->isInSheetView()) {
        return;
    }
    if (currentLayout() == nullptr) {
        appendHistory(tl("Works on a layout: open its tab first."));
        return;
    }
    canvasWidget_->cancelPointRequest();
    auto chosen = canvasWidget_->currentSheetView();
    for (const auto& entity : document_.entities()) {
        const auto* layer = document_.findLayer(entity.layerId);
        const bool shown = layer == nullptr || (layer->visible && !layer->frozen);
        if (!canvasWidget_->currentSheetView() && shown && entity.space == document_.currentSpace()
            && !document_.isOutOfReach(entity) && std::holds_alternative<core::model::SheetView>(entity.geometry)) {
            chosen = entity.id;
        }
    }
    if (!chosen) {
        appendHistory(tl("MSPACE The sheet has no viewport. MVIEW adds one."));
        return;
    }
    canvasWidget_->cancelActiveTool();
    static_cast<void>(canvasWidget_->enterSheetView(*chosen));
}

void MainWindow::closeSheetView() {
    if (canvasWidget_->isInSheetView()) {
        canvasWidget_->leaveSheetView();
    } else {
        appendHistory(currentLayout() == nullptr ? tl("Works on a layout: open its tab first.") : tl("PSPACE No viewport is open."));
    }
}

void MainWindow::refreshHiddenObjects() {
    if (statusIsolateGroup_ != nullptr) {
        statusIsolateGroup_->setVisible(!document_.hiddenObjects().empty());
    }
}

void MainWindow::refreshLayoutTabs() {
    refreshHiddenObjects();
    if (layoutTabsRow_ == nullptr) {
        return;
    }
    QStringList names{QStringLiteral("Model")};
    int current = 0;
    for (const auto& layout : document_.layouts()) {
        if (layout.id == document_.currentSpace()) {
            current = static_cast<int>(names.size());
        }
        names << QString::fromStdString(layout.name);
    }
    activeLayoutTabIndex_ = current;
    std::erase_if(selectedLayouts_, [this](core::model::SpaceId id) { return document_.findLayout(id) == nullptr; });

    while (layoutTabButtons_.size() > static_cast<std::size_t>(names.size())) {
        // One of them may be the sender of the click handled now.
        layoutTabButtons_.back()->hide();
        layoutTabButtons_.back()->deleteLater();
        layoutTabButtons_.pop_back();
    }
    while (layoutTabButtons_.size() < static_cast<std::size_t>(names.size())) {
        const int index = static_cast<int>(layoutTabButtons_.size());
        LayoutTabButton::Dragging dragging;
        if (index > 0) { // the model is always the first
            dragging.moved = [this, index](const QPoint& at) { dragLayoutTab(index, at); };
            dragging.ended = [this, index](bool dropped) { dropLayoutTab(index, dropped); };
        }
        auto* button = new LayoutTabButton{std::move(dragging), layoutTabsRow_->parentWidget()};
        button->setObjectName(QStringLiteral("layoutTab%1").arg(index));
        connect(button, &QToolButton::clicked, this, [this, button, index] { clickLayoutTab(index, button->keys()); });
        layoutTabsRow_->insertWidget(index, button);
        layoutTabButtons_.push_back(button);
    }

    const QString activeStyle = QStringLiteral(
        "QToolButton { background-color: #2b2d30; color: #dfe1e5; border: none; border-top: 2px solid #3574f0;"
        " padding: 0 10px; font-size: 11px; }"
    );
    const QString inactiveStyle = QStringLiteral(
        "QToolButton { background-color: transparent; color: #ced0d6; border: none; padding: 0 8px; font-size: 11px; }"
        "QToolButton:hover { color: #ffffff; background-color: #393b40; }"
    );
    const QString selectedStyle = QStringLiteral(
        "QToolButton { background-color: #2e436e; color: #dfe1e5; border: none; padding: 0 8px; font-size: 11px; }"
    );
    const QString activeSelectedStyle = QStringLiteral(
        "QToolButton { background-color: #2e436e; color: #dfe1e5; border: none; border-top: 2px solid #3574f0;"
        " padding: 0 10px; font-size: 11px; }"
    );
    for (std::size_t i = 0; i < layoutTabButtons_.size(); ++i) {
        const bool active = static_cast<int>(i) == current;
        const bool selected = i > 0 && std::ranges::contains(selectedLayouts_, document_.layouts()[i - 1].id);
        const auto& style = selected ? (active ? activeSelectedStyle : selectedStyle) : active ? activeStyle : inactiveStyle;
        // "&" would mark a shortcut.
        layoutTabButtons_[i]->setText(QString{names[static_cast<qsizetype>(i)]}.replace(QLatin1Char('&'), QStringLiteral("&&")));
        if (layoutTabButtons_[i]->styleSheet() != style) {
            layoutTabButtons_[i]->setStyleSheet(Theme::css(style));
        }
    }

    const bool onSheet = current > 0;
    if (statusModelOrPaperBtn_ != nullptr) {
        statusModelOrPaperBtn_->setText(onSheet ? tl("PAPER") : QStringLiteral("MODEL"));
    }
    if (statusGridGroup_ != nullptr) {
        statusGridGroup_->setVisible(!onSheet && sbShowGrid_);
    }
    refreshAnnotation();
}

std::vector<core::model::Layout> MainWindow::selectedLayouts() const {
    auto out = document_.layouts();
    std::erase_if(out, [this](const core::model::Layout& l) { return !std::ranges::contains(selectedLayouts_, l.id); });
    return out;
}

void MainWindow::selectAllLayouts() {
    selectedLayouts_.clear();
    for (const auto& layout : document_.layouts()) {
        selectedLayouts_.push_back(layout.id);
    }
    refreshLayoutTabs();
    appendHistory(selectedLayouts_.empty() ? tl("There are no layouts in this drawing.") : tl("Selected layouts: %1").arg(selectedLayouts_.size()));
}

void MainWindow::clickLayoutTab(int index, Qt::KeyboardModifiers keys) {
    const auto& layouts = document_.layouts();
    if (index == 0 || static_cast<std::size_t>(index) > layouts.size() || !(keys & (Qt::ControlModifier | Qt::ShiftModifier))) {
        selectedLayouts_.clear();
        switchToLayoutTab(index);
        return;
    }
    if (selectedLayouts_.empty() && currentLayout() != nullptr) {
        selectedLayouts_.push_back(currentLayout()->id);
    }
    const auto clicked = layouts[static_cast<std::size_t>(index) - 1].id;
    if (keys & Qt::ShiftModifier) {
        const int from = std::max(activeLayoutTabIndex_, 1); // the model is not printed with the others
        selectedLayouts_.clear();
        for (int i = std::min(from, index); i <= std::max(from, index); ++i) {
            selectedLayouts_.push_back(layouts[static_cast<std::size_t>(i) - 1].id);
        }
    } else if (std::erase(selectedLayouts_, clicked) == 0) {
        selectedLayouts_.push_back(clicked);
    }
    refreshLayoutTabs();
}

void MainWindow::dragLayoutTab(int index, const QPoint& globalPos) {
    auto* row = layoutTabsRow_->parentWidget();
    if (layoutDropMark_ == nullptr) {
        layoutDropMark_ = new QFrame{row};
        layoutDropMark_->setObjectName(QStringLiteral("layoutDropMark"));
        layoutDropMark_->setStyleSheet(Theme::css(QStringLiteral("background-color: #3574f0;")));
        layoutDropMark_->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    const QPoint at = row->mapFromGlobal(globalPos);
    constexpr int kFar = 60; // pixels above or below the row
    layoutDropAt_.reset();
    if (at.y() < -kFar || at.y() > row->height() + kFar) {
        layoutDropMark_->hide();
        return;
    }
    std::size_t before = 0;
    while (before + 1 < layoutTabButtons_.size() && layoutTabButtons_[before + 1]->geometry().center().x() < at.x()) {
        ++before;
    }
    layoutDropAt_ = before;
    // On both sides of the dragged tab it stays where it is.
    const auto dragged = static_cast<std::size_t>(index - 1);
    if (before == dragged || before == dragged + 1) {
        layoutDropMark_->hide();
        return;
    }
    constexpr int kWidth = 2; // as wide as the space between tabs
    layoutDropMark_->setGeometry(layoutTabButtons_[before]->geometry().right() + 1, 0, kWidth, row->height());
    if (before + 1 == layoutTabButtons_.size()) {
        layoutDropMark_->move(row->width() - kWidth, 0); // there is no space after the last one
    }
    layoutDropMark_->raise();
    layoutDropMark_->show();
}

void MainWindow::dropLayoutTab(int index, bool dropped) {
    if (layoutDropMark_ != nullptr) {
        layoutDropMark_->hide();
    }
    const auto before = std::exchange(layoutDropAt_, std::nullopt);
    const auto from = static_cast<std::size_t>(index - 1);
    if (!dropped || !before || from >= document_.layouts().size()) {
        return;
    }
    const auto to = *before > from ? *before - 1 : *before;
    if (auto change = core::commands::moveLayout(document_, document_.layouts()[from].id, to)) {
        canvasWidget_->leaveSheetView();
        undoStack_.executeAndPush(std::move(change), document_);
    }
}

void MainWindow::switchToLayoutTab(int layoutIndex) {
    const auto& layouts = document_.layouts();
    const auto index = static_cast<std::size_t>(std::clamp(layoutIndex, 0, static_cast<int>(layouts.size())));
    const auto space = index == 0 ? core::model::SpaceId::model() : layouts[index - 1].id;
    if (canvasWidget_ == nullptr || space == document_.currentSpace()) {
        refreshLayoutTabs();
        return;
    }
    selectedLayouts_.clear();
    const QString name = index == 0 ? QStringLiteral("Model") : QString::fromStdString(layouts[index - 1].name);
    canvasWidget_->showSpace(space);
    refreshLayoutTabs();
    refreshPropertiesPanel();
    appendHistory(tl("Command:  <Switching to: %1>").arg(name));
}

void MainWindow::addLayout() {
    if (blockEdit_) {
        appendHistory(tl("LAYOUT Close the block editor first."));
        return;
    }
    canvasWidget_->leaveSheetView();
    auto layout = document_.makeLayout();
    if (!document_.layouts().empty()) { // like the last one
        const auto& last = document_.layouts().back();
        layout.width = last.width;
        layout.height = last.height;
        layout.margin = last.margin;
        layout.monochrome = last.monochrome;
    }
    undoStack_.executeAndPush(core::commands::addLayout(document_, std::move(layout)), document_);
    switchToLayoutTab(static_cast<int>(document_.layouts().size()));
}

void MainWindow::openPageSetup() {
    canvasWidget_->leaveSheetView();
    auto chosen = selectedLayouts();
    if (const auto* layout = currentLayout(); layout != nullptr) {
        if (chosen.empty()) {
            chosen.push_back(*layout);
        }
        // The one that is seen gives the first values.
        std::ranges::partition(chosen, [&](const auto& other) { return other.id == layout->id; });
    }
    if (chosen.empty()) {
        appendHistory(tl("PAGESETUP Open a layout tab or add a layout with the + button."));
        return;
    }
    QStringList others;
    for (const auto& other : document_.layouts()) {
        if (other.id != chosen.front().id) {
            others << QString::fromStdString(other.name);
        }
    }
    PageSetupDialog dialog{std::move(chosen), others, this};
    if (dialog.exec() == QDialog::Accepted) {
        applyPageSetup(dialog.layouts());
    }
}

void MainWindow::applyPageSetup(const std::vector<core::model::Layout>& changed) {
    auto layouts = document_.layouts();
    bool resized = false;
    for (const auto& layout : changed) {
        const auto it = std::ranges::find(layouts, layout.id, &core::model::Layout::id);
        if (it == layouts.end()) {
            continue;
        }
        resized = resized || (layout.id == document_.currentSpace() && (it->width != layout.width || it->height != layout.height));
        *it = layout;
    }
    if (layouts == document_.layouts()) {
        return;
    }
    undoStack_.executeAndPush(
        std::make_unique<core::commands::SetLayoutsCommand>(std::move(layouts), "Page setup"), document_
    );
    if (resized) {
        canvasWidget_->zoomExtents();
    }
}

void MainWindow::removeLayouts() {
    auto removed = selectedLayouts_;
    if (removed.empty() && currentLayout() != nullptr) {
        removed.push_back(currentLayout()->id);
    }
    if (!removed.empty()) {
        canvasWidget_->leaveSheetView();
        undoStack_.executeAndPush(core::commands::removeLayouts(document_, removed), document_);
    }
}

void MainWindow::askForPublishing() {
    if (drawing().layouts().empty()) {
        appendHistory(tl("PUBLISH There are no layouts in this drawing. Add one with the + button."));
        return;
    }
    const QString name = QFileInfo{documentDisplayName()}.completeBaseName();
    QString path = QFileDialog::getSaveFileName(
        this, tl("Save PDF"), QDir{startFolder()}.filePath(name + QStringLiteral(".pdf")), tl("PDF document (*.pdf)")
    );
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo{path}.suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive) != 0) {
        path += QStringLiteral(".pdf");
    }
    publishLayouts(path);
}

bool MainWindow::publishLayouts(const QString& path) {
    const auto selected = selectedLayouts_; // applying a block may forget them
    canvasWidget_->finishTextEditing();
    if (!applyBlockEdit()) { // the sheets show the block as it is now
        return false;
    }
    canvasWidget_->leaveSheetView();
    updateFields(fieldFacts(filePath_));
    std::vector<PlotPage> pages;
    for (const auto& layout : drawing().layouts()) {
        if (selected.empty() || std::ranges::contains(selected, layout.id)) {
            pages.push_back({layout, std::nullopt});
        }
    }
    if (const auto done = writePdf(path, drawing(), pages); !done) {
        QMessageBox::warning(this, tl("Publish"), done.error());
        return false;
    }
    tellMissingMaps();
    rememberFolder(path);
    appendHistory(tl("Saved: %1 (pages: %2)").arg(QDir::toNativeSeparators(path)).arg(pages.size()));
    return true;
}

void MainWindow::plot(bool toPdf) {
    const auto together = selectedLayouts();
    if (toPdf && !together.empty()) {
        askForPublishing();
        return;
    }
    canvasWidget_->leaveSheetView();
    canvasWidget_->finishTextEditing();
    updateFields(fieldFacts(filePath_));
    const auto* layout = together.empty() ? currentLayout() : &together.front();
    core::model::Layout sheet;
    if (layout != nullptr) {
        sheet = *layout;
    } else {
        sheet = modelSheet_;
        sheet.name = documentDisplayName().toStdString();
    }
    PlotDialog dialog{document_, sheet, layout == nullptr, toPdf, this};
    if (!together.empty()) {
        dialog.setWindowTitle(tl("Plot Selected Layouts (%1)").arg(together.size()));
    }
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (!together.empty() && dialog.printerName().isEmpty()) {
        askForPublishing();
        return;
    }
    const auto page = dialog.page();
    if (layout == nullptr) {
        modelSheet_ = page.layout;
    }

    std::expected<void, QString> done;
    QString message;
    if (const QString printerName = dialog.printerName(); printerName.isEmpty()) {
        const QFileInfo drawing{documentDisplayName()};
        QString name = drawing.completeBaseName();
        if (layout != nullptr) {
            name += QStringLiteral(" - ") + QString::fromStdString(layout->name);
        }
        QString path = QFileDialog::getSaveFileName(
            this, tl("Save PDF"),
            QDir{startFolder()}.filePath(name + QStringLiteral(".pdf")), tl("PDF document (*.pdf)")
        );
        if (path.isEmpty()) {
            return;
        }
        if (QFileInfo{path}.suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive) != 0) {
            path += QStringLiteral(".pdf");
        }
        done = writePdf(path, document_, page);
        message = tl("Saved: %1").arg(QDir::toNativeSeparators(path));
    } else {
        QPrinter printer{QPrinter::HighResolution};
        printer.setPrinterName(printerName);
        printer.setCopyCount(dialog.copies());
        printer.setDocName(documentDisplayName());
        if (together.empty()) {
            done = printPage(printer, document_, page);
        }
        for (const auto& each : together) { // the sheets may differ in size
            done = printPage(printer, document_, {each, std::nullopt});
            if (!done) {
                break;
            }
        }
        message = tl("Sent to printer: %1").arg(printerName);
    }
    if (!done) {
        QMessageBox::warning(this, tl("Plot"), done.error());
        return;
    }
    appendHistory(message);
    tellMissingMaps();
}

} // namespace pongocad::ui
