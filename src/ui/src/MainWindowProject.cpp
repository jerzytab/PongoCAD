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

namespace microcad::ui {

namespace {

ProjectDialog::Facts factsAbout(const core::model::Document& drawing, const std::optional<std::filesystem::path>& path) {
    ProjectDialog::Facts facts;
    const QLocale locale{QLocale::Polish};
    if (path) {
        const QFileInfo file{toQString(*path)};
        facts << std::pair{QStringLiteral("Plik:"), QDir::toNativeSeparators(file.absoluteFilePath())};
        if (file.exists()) {
            facts << std::pair{
                QStringLiteral("Zapisany:"),
                QStringLiteral("%1, %2").arg(
                    locale.toString(file.lastModified(), QStringLiteral("d MMMM yyyy, HH:mm")),
                    locale.formattedDataSize(file.size())
                )
            };
        }
    } else {
        facts << std::pair{QStringLiteral("Plik:"), QStringLiteral("jeszcze niezapisany")};
    }
    const auto references = std::ranges::count_if(drawing.blocks(), [](const auto& block) { return isReference(*block); });
    const auto number = [&](auto count) { return locale.toString(static_cast<qlonglong>(count)); };
    facts << std::pair{QStringLiteral("Obiekty:"), number(drawing.entities().size())}
          << std::pair{QStringLiteral("Warstwy:"), number(drawing.layers().size())}
          << std::pair{QStringLiteral("Bloki:"), number(std::ssize(drawing.blocks()) - references)}
          << std::pair{QStringLiteral("Odnośniki:"), number(references)}
          << std::pair{QStringLiteral("Arkusze:"), number(drawing.layouts().size())};
    return facts;
}

} // namespace

void MainWindow::openProjectDialog() {
    if (blockEdit_) {
        appendHistory(QStringLiteral("WŁAŚCIWOŚCIRYS Najpierw zamknij edycję bloku: właściwości ma cały rysunek."));
        return;
    }
    canvasWidget_->finishTextEditing();
    ProjectDialog dialog{document_.project(), canvasWidget_->defaultColors(), factsAbout(document_, filePath_), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (const auto defaults = dialog.newDefaults()) {
        defaults->save();
        canvasWidget_->setDefaultColors(*defaults);
    }
    if (dialog.project() != document_.project()) {
        undoStack_.executeAndPush(std::make_unique<core::commands::SetProjectCommand>(dialog.project()), document_);
    }
}

} // namespace microcad::ui
