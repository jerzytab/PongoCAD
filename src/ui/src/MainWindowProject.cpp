// MainWindow: properties of the project.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/References.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/DocumentFile.hpp>
#include <microcad/ui/ProjectDialog.hpp>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QLocale>

#include <algorithm>

#include "Translated.hpp"

namespace microcad::ui {

namespace {

ProjectDialog::Facts factsAbout(const core::model::Document& drawing, const std::optional<std::filesystem::path>& path) {
    ProjectDialog::Facts facts;
    const QLocale locale = programLocale();
    if (path) {
        const QFileInfo file{toQString(*path)};
        facts << std::pair{tl("File:"), QDir::toNativeSeparators(file.absoluteFilePath())};
        if (file.exists()) {
            facts << std::pair{
                tl("Saved:"),
                QStringLiteral("%1, %2").arg(
                    locale.toString(file.lastModified(), QStringLiteral("d MMMM yyyy, HH:mm")),
                    locale.formattedDataSize(file.size())
                )
            };
        }
    } else {
        facts << std::pair{tl("File:"), tl("not saved yet")};
    }
    const auto references = std::ranges::count_if(drawing.blocks(), [](const auto& block) { return isReference(*block); });
    const auto number = [&](auto count) { return locale.toString(static_cast<qlonglong>(count)); };
    facts << std::pair{tl("Objects:"), number(drawing.entities().size())}
          << std::pair{tl("Layers:"), number(drawing.layers().size())}
          << std::pair{tl("Blocks:"), number(std::ssize(drawing.blocks()) - references)}
          << std::pair{tl("References:"), number(references)}
          << std::pair{tl("Sheets:"), number(drawing.layouts().size())};
    return facts;
}

} // namespace

void MainWindow::openProjectDialog() {
    if (blockEdit_) {
        appendHistory(tl("DWGPROPS Close the block editor first: properties belong to the whole drawing."));
        return;
    }
    canvasWidget_->finishTextEditing();
    ProjectDialog dialog{document_.project(), canvasWidget_->defaultColors(), factsAbout(document_, filePath_), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (const auto defaults = dialog.newDefaults()) {
        canvasWidget_->setDefaultColors(*defaults);
    }
    if (dialog.project() != document_.project()) {
        undoStack_.executeAndPush(std::make_unique<core::commands::SetProjectCommand>(dialog.project()), document_);
    }
}

} // namespace microcad::ui
