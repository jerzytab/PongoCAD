// MainWindow: notes pinned to objects.

#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/core/commands/Notes.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include "MainWindowShared.hpp"
#include "NoteDialog.hpp"
#include "NotesDialog.hpp"
#include "NotesReport.hpp"
#include "Translated.hpp"

#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMessageBox>
#include <QSettings>

#include <algorithm>
#include <memory>
#include <tuple>

namespace pongocad::ui {

namespace model = core::model;

namespace {

constexpr auto kAuthor = "notes/author";

} // namespace

void MainWindow::registerNoteCommands() {
    commandHandlers_.insert_or_assign("NOTE", [this] { askForNote(); });
    commandHandlers_.insert_or_assign("NOTES", [this] { openNotes(); });
}

void MainWindow::followNotes() {
    connect(canvasWidget_, &CanvasWidget::noteRequested, this, [this](quint64 number) { openNotes(number); });
    connect(canvasWidget_, &CanvasWidget::repainted, this, [this] {
        if (auto* dialog = findChild<NotesDialog*>(Qt::FindDirectChildrenOnly); dialog != nullptr && dialog->isVisible()) {
            dialog->follow();
        }
    });
}

void MainWindow::askForNote() {
    if (blockEdit_) { // a block has no notes
        appendHistory(tl("NOTE Close the block editor first."));
        return;
    }
    const auto selected = canvasWidget_->selectedEntityIds();
    if (!selected.empty()) {
        addNoteTo({selected.begin(), selected.end()});
        return;
    }
    canvasWidget_->requestObject(tl("Click the object the note is about"), [this](std::optional<model::EntityId> id) {
        if (id) {
            addNoteTo({*id});
        }
    });
}

void MainWindow::addNoteTo(const std::vector<model::EntityId>& ids) {
    auto notes = document_.notes();
    model::Note note{.number = model::nextNoteNumber(notes), .objects = ids, .space = document_.currentSpace()};
    note.place = model::pinOf(document_, note);
    note.author = QSettings{}.value(kAuthor, QString::fromStdString(document_.project().author)).toString().toStdString();
    NoteDialog dialog{note, startFolder(), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    note = dialog.note();
    note.written = QDateTime::currentDateTime().toString(Qt::ISODate).toStdString();
    QSettings{}.setValue(kAuthor, QString::fromStdString(note.author));
    notes.push_back(std::move(note));
    undoStack_.executeAndPush(std::make_unique<core::commands::SetNotesCommand>(std::move(notes), "NOTE"), document_);
    canvasWidget_->clearSelection();
}

void MainWindow::openNotes(std::optional<std::uint64_t> number) {
    canvasWidget_->finishTextEditing();
    canvasWidget_->cancelActiveTool();
    const auto change = [this](std::vector<model::Note> notes) {
        undoStack_.executeAndPush(std::make_unique<core::commands::SetNotesCommand>(std::move(notes), "NOTES"), document_);
        canvasWidget_->update();
    };
    auto* dialog = findChild<NotesDialog*>(Qt::FindDirectChildrenOnly);
    if (dialog == nullptr) {
        dialog = new NotesDialog{
            {
                .notes = [this] { return activeDocTabIndex_ >= 0 ? document_.notes() : std::vector<model::Note>{}; },
                .hasObjects = [this](const model::Note& note) { return !model::objectsOf(document_, note).empty(); },
                .show = [this](const model::Note& note) {
                    auto ids = model::objectsOf(document_, note);
                    core::geometry::BoundingBox area;
                    for (const auto id : ids) {
                        area.expandToInclude(document_.findEntity(id)->boundingBox());
                    }
                    if (ids.empty()) {
                        showArea(note.space, {note.place, note.place});
                    } else {
                        showObjects(note.space, area, std::move(ids));
                    }
                },
                .edit = [this, change](const model::Note& note) {
                    NoteDialog editor{note, startFolder(), this};
                    auto notes = document_.notes();
                    const auto its = std::ranges::find(notes, note.number, &model::Note::number);
                    if (editor.exec() == QDialog::Accepted && its != notes.end()) {
                        const auto now = editor.note();
                        const auto said = [](const model::Note& one) { return std::tie(one.text, one.picture, one.state, one.author); };
                        if (said(now) != said(*its)) {
                            *its = now;
                            change(std::move(notes));
                        }
                    }
                },
                .remove = [this, change](std::uint64_t removed) {
                    auto notes = document_.notes();
                    std::erase_if(notes, [&](const model::Note& note) { return note.number == removed; });
                    change(std::move(notes));
                },
                .report = [this](const std::vector<model::Note>& notes) { askForNotesReport(notes); },
                .arePinsShown = [this] { return canvasWidget_->preferences().notes; },
                .showPins = [this](bool shown) {
                    auto preferences = canvasWidget_->preferences();
                    preferences.notes = shown;
                    canvasWidget_->setPreferences(preferences);
                },
                .state = [this] { return std::pair{activeDocTabIndex_, document_.revision()}; },
            },
            this
        };
        placeInCorner(*dialog);
    }
    dialog->follow();
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
    if (number) {
        dialog->select(*number);
    }
}

void MainWindow::askForNotesReport(const std::vector<model::Note>& notes) {
    const auto name = QFileInfo{documentDisplayName()}.completeBaseName();
    auto path = QFileDialog::getSaveFileName(
        this, tl("Report of Notes"), QDir{startFolder()}.filePath(name + tl(" - notes") + QStringLiteral(".pdf")), tl("PDF files (*.pdf)")
    );
    if (path.isEmpty()) {
        return;
    }
    if (!path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) {
        path += QStringLiteral(".pdf");
    }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const auto done = writeNotesPdf(path, document_, notes, documentDisplayName());
    QGuiApplication::restoreOverrideCursor();
    if (!done) {
        QMessageBox::warning(this, tl("Report of Notes"), done.error());
        return;
    }
    appendHistory(tl("Saved: %1").arg(QDir::toNativeSeparators(path)));
}

} // namespace pongocad::ui
