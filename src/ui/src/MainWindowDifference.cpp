// MainWindow: the tab with the changes of a file, and open files that git has written.

#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/DifferencePage.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ScriptEditorPage.hpp>

#include "CodeColors.hpp"
#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <QDir>
#include <QFileInfo>
#include <QStackedWidget>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

void MainWindow::showDifferenceOf(const QString& root, const ChangedFile& file) {
    if (differencePage_ == nullptr) {
        differencePage_ = new DifferencePage{
            {
                .document = [this](const QString& path) { return openDocument(path); },
                .text = [this](const QString& path) { return openText(path); },
                .open = [this](const QString& path) { isScriptFile(path) ? openScript(path) : static_cast<void>(showDrawingFile(path)); },
            },
            centralStack_
        };
        centralStack_->addWidget(differencePage_);
    }
    differenceOpen_ = true;
    differencePage_->showFile(root, file);
    switchToDifference();
}

void MainWindow::switchToDifference() {
    if (!isDifferenceShown()) {
        scriptBehind_ = isScriptShown();
        canvasWidget_->finishTextEditing();
        canvasWidget_->cancelActiveTool();
        centralStack_->setCurrentWidget(differencePage_);
        showDrawingControls(false);
        differencePage_->refresh();
    }
    updateDocumentTitle();
}

bool MainWindow::isDifferenceShown() const { return differencePage_ != nullptr && centralStack_->currentWidget() == differencePage_; }

void MainWindow::closeDifference() {
    differenceOpen_ = false;
    if (!isDifferenceShown()) {
        refreshDrawingTabs();
    } else if (scriptBehind_ && scriptEditor_->current() >= 0) {
        switchToScript(scriptEditor_->current());
    } else {
        leaveScripts();
    }
}

std::function<void()> MainWindow::wayBack() {
    return [this, drawing = activeDocTabIndex_, script = isScriptShown(), difference = isDifferenceShown(), behind = scriptBehind_] {
        if (drawing >= 0) {
            switchToDrawingTab(drawing);
        }
        if (script) {
            switchToScript(scriptEditor_->current());
        } else if (difference) {
            switchToDifference();
            scriptBehind_ = behind;
            updateDocumentTitle();
        }
    };
}

std::optional<core::model::Document> MainWindow::openDocument(const QString& path) const {
    const int open = findOpenDrawing(toPath(path));
    if (open < 0) {
        return std::nullopt;
    }
    return open == activeDocTabIndex_ ? drawing() : drawings_[static_cast<std::size_t>(open)].document;
}

std::optional<QString> MainWindow::openText(const QString& path) const {
    const int open = scriptEditor_->find(path);
    return open >= 0 ? std::optional{scriptEditor_->text(open)} : std::nullopt;
}

void MainWindow::noteOpenFiles() {
    notedFiles_.clear();
    const auto note = [this](const QString& path) {
        const QFileInfo file{path};
        notedFiles_.push_back({.path = path, .exists = file.exists(), .size = file.size(), .written = file.lastModified()});
    };
    for (int i = 0; i < static_cast<int>(drawings_.size()); ++i) {
        if (const auto& path = drawingPath(i)) {
            note(toQString(*path));
        }
    }
    for (int i = 0; i < scriptEditor_->count(); ++i) {
        if (const auto path = scriptEditor_->path(i); !path.isEmpty()) {
            note(path);
        }
    }
}

void MainWindow::readChangedFiles(const QStringList& given) {
    const auto goBack = wayBack();
    bool anyDrawing = false;
    for (const auto& before : std::exchange(notedFiles_, {})) {
        const QFileInfo now{before.path};
        const bool isGiven = std::ranges::any_of(given, [&](const QString& path) { return QFileInfo{path} == now; });
        if (!now.exists()) {
            if (before.exists) {
                appendHistory(tl("This branch does not have the file %1. It stays open.").arg(QDir::toNativeSeparators(before.path)));
            }
            continue;
        }
        if (!isGiven && before.exists && now.size() == before.size && now.lastModified() == before.written) {
            continue;
        }
        const int script = scriptEditor_->find(before.path);
        const int open = script < 0 ? findOpenDrawing(toPath(before.path)) : -1;
        const bool modified = script >= 0 ? scriptEditor_->isModified(script) : isDrawingModified(open);
        if (modified && !isGiven) {
            appendHistory(tl("The file %1 has changed on the disk, and it has unsaved changes here. Saving will write over it.").arg(QDir::toNativeSeparators(before.path)));
        } else if (script >= 0) {
            scriptEditor_->reload(script);
        } else if (open >= 0) {
            reloadDrawing(open);
            anyDrawing = true;
        }
    }
    if (anyDrawing) {
        goBack();
    }
    if (isDifferenceShown()) {
        differencePage_->refresh();
    }
}

} // namespace pongocad::ui
