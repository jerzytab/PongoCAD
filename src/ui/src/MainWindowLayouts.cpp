// Layout tabs, page setup and printing.

#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/CommandLineDock.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/PageSetupDialog.hpp>
#include <microcad/ui/Plot.hpp>
#include <microcad/ui/PlotDialog.hpp>

#include "MainWindowShared.hpp"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPrinter>
#include <QToolButton>

#include <algorithm>
#include <utility>

namespace microcad::ui {

void MainWindow::registerLayoutCommands() {
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        commandHandlers_.insert_or_assign(std::string{name}, std::move(handler));
    };
    on("NOWYUKŁAD", [this] { addLayout(); });
    on("USTAWIENIASTRONY", [this] { openPageSetup(); });
    on("DRUKUJ", [this] { plot(false); });
    on("PODGLĄD", [this] { plot(false); }); // the dialog is the preview
    on("EKSPORTPDF", [this] { plot(true); });
}

const core::model::Layout* MainWindow::currentLayout() const {
    return document_.findLayout(document_.currentSpace());
}

void MainWindow::refreshLayoutTabs() {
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

    while (layoutTabButtons_.size() > static_cast<std::size_t>(names.size())) {
        // One of them may be the sender of the click handled now.
        layoutTabButtons_.back()->hide();
        layoutTabButtons_.back()->deleteLater();
        layoutTabButtons_.pop_back();
    }
    while (layoutTabButtons_.size() < static_cast<std::size_t>(names.size())) {
        const int index = static_cast<int>(layoutTabButtons_.size());
        auto* button = new QToolButton{layoutTabsRow_->parentWidget()};
        button->setObjectName(QStringLiteral("layoutTab%1").arg(index));
        button->setFixedHeight(22);
        button->setCursor(Qt::PointingHandCursor);
        connect(button, &QToolButton::clicked, this, [this, index] { switchToLayoutTab(index); });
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
    for (std::size_t i = 0; i < layoutTabButtons_.size(); ++i) {
        const auto& style = static_cast<int>(i) == current ? activeStyle : inactiveStyle;
        // "&" would mark a shortcut.
        layoutTabButtons_[i]->setText(QString{names[static_cast<qsizetype>(i)]}.replace(QLatin1Char('&'), QStringLiteral("&&")));
        if (layoutTabButtons_[i]->styleSheet() != style) {
            layoutTabButtons_[i]->setStyleSheet(style);
        }
    }

    const bool onSheet = current > 0;
    if (statusModelOrPaperBtn_ != nullptr) {
        statusModelOrPaperBtn_->setText(onSheet ? QStringLiteral("PAPIER") : QStringLiteral("MODEL"));
    }
    if (statusGridGroup_ != nullptr) {
        statusGridGroup_->setVisible(!onSheet && sbShowGrid_);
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
    const QString name = index == 0 ? QStringLiteral("Model") : QString::fromStdString(layouts[index - 1].name);
    canvasWidget_->showSpace(space);
    refreshLayoutTabs();
    refreshPropertiesPanel();
    appendHistory(QStringLiteral("Polecenie:  <Przełączanie na: %1>").arg(name));
}

void MainWindow::addLayout() {
    if (blockEdit_) {
        appendHistory(QStringLiteral("NOWYUKŁAD Najpierw zamknij edytor bloku."));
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
    const auto* layout = currentLayout();
    if (layout == nullptr) {
        appendHistory(QStringLiteral("USTAWIENIASTRONY Otwórz zakładkę układu lub dodaj nowy układ przyciskiem +."));
        return;
    }
    QStringList others;
    for (const auto& other : document_.layouts()) {
        if (other.id != layout->id) {
            others << QString::fromStdString(other.name);
        }
    }
    PageSetupDialog dialog{*layout, others, this};
    if (dialog.exec() == QDialog::Accepted) {
        applyPageSetup(dialog.layout());
    }
}

void MainWindow::applyPageSetup(const core::model::Layout& changed) {
    auto layouts = document_.layouts();
    const auto it = std::ranges::find(layouts, changed.id, &core::model::Layout::id);
    if (it == layouts.end() || *it == changed) {
        return;
    }
    const bool resized = it->sheet().width() != changed.sheet().width() || it->sheet().height() != changed.sheet().height();
    *it = changed;
    undoStack_.executeAndPush(
        std::make_unique<core::commands::SetLayoutsCommand>(std::move(layouts), "Ustawienia strony"), document_
    );
    if (resized) {
        canvasWidget_->zoomExtents();
    }
}

void MainWindow::removeCurrentLayout() {
    if (const auto* layout = currentLayout()) {
        canvasWidget_->leaveSheetView();
        undoStack_.executeAndPush(core::commands::removeLayout(document_, layout->id), document_);
    }
}

void MainWindow::plot(bool toPdf) {
    canvasWidget_->leaveSheetView();
    const auto* layout = currentLayout();
    core::model::Layout sheet;
    if (layout != nullptr) {
        sheet = *layout;
    } else {
        sheet = modelSheet_;
        sheet.name = documentDisplayName().toStdString();
    }
    PlotDialog dialog{document_, sheet, layout == nullptr, toPdf, this};
    if (dialog.exec() != QDialog::Accepted) {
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
            this, QStringLiteral("Zapisz PDF"),
            QDir{startFolder()}.filePath(name + QStringLiteral(".pdf")), QStringLiteral("Dokument PDF (*.pdf)")
        );
        if (path.isEmpty()) {
            return;
        }
        if (QFileInfo{path}.suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive) != 0) {
            path += QStringLiteral(".pdf");
        }
        done = writePdf(path, document_, page);
        message = QStringLiteral("Zapisano: %1").arg(QDir::toNativeSeparators(path));
    } else {
        QPrinter printer{QPrinter::HighResolution};
        printer.setPrinterName(printerName);
        printer.setCopyCount(dialog.copies());
        printer.setDocName(documentDisplayName());
        done = printPage(printer, document_, page);
        message = QStringLiteral("Wysłano do drukarki: %1").arg(printerName);
    }
    if (!done) {
        QMessageBox::warning(this, QStringLiteral("Drukuj"), done.error());
        return;
    }
    appendHistory(message);
}

} // namespace microcad::ui
