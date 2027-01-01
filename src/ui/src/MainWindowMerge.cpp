// MainWindow: merging branches in a tab.

#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ScriptEditorPage.hpp>

#include "CodeColors.hpp"
#include "MergePage.hpp"
#include "Translated.hpp"

#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>

#include <memory>
#include <utility>

namespace pongocad::ui {

MergePage& MainWindow::mergePage() {
    if (mergePage_ == nullptr) {
        mergePage_ = new MergePage{
            {
                .finish = [this](std::shared_ptr<const BranchMerge> merge, MergeAnswers answers) { commitPanel_->finishMerge(std::move(merge), std::move(answers)); },
                .giveUp = [this] { (void)closeMerge(); },
                .withdraw = [this] { commitPanel_->withdrawMerge(); },
                .files = filesForDifferences(),
            },
            centralStack_
        };
        centralStack_->addWidget(mergePage_);
    }
    return *mergePage_;
}

void MainWindow::askAboutMerge(std::shared_ptr<const BranchMerge> merge) {
    if (!mayDropMerge()) {
        return;
    }
    mergePage().ask(std::move(merge));
    mergeOpen_ = true;
    switchToMerge();
}

void MainWindow::showMerged(std::shared_ptr<const BranchMerge> merge) {
    mergePage().showDone(std::move(merge));
    mergeOpen_ = true;
    switchToMerge();
}

void MainWindow::switchToMerge() {
    if (!isMergeShown()) {
        showGitPage(mergePage_);
        mergePage_->refresh();
    }
    updateDocumentTitle();
}

void MainWindow::showGitPage(QWidget* page) {
    if (!isDifferenceShown() && !isMergeShown()) {
        scriptBehind_ = isScriptShown();
    }
    canvasWidget_->finishTextEditing();
    canvasWidget_->cancelActiveTool();
    centralStack_->setCurrentWidget(page);
    showDrawingControls(false);
}

bool MainWindow::isMergeShown() const { return mergePage_ != nullptr && centralStack_->currentWidget() == mergePage_; }

bool MainWindow::mayDropMerge() {
    if (!mergeOpen_ || !mergePage_->isUnfinished()) {
        return true;
    }
    QMessageBox box{
        QMessageBox::Question, tl("Merge Changes"), tl("Give up merging? Your answers will be lost. The files have not changed, so you can begin again later."), QMessageBox::NoButton, this
    };
    box.setObjectName(QStringLiteral("giveUpMerge"));
    const auto* giveUp = box.addButton(tl("Give Up"), QMessageBox::YesRole);
    box.setDefaultButton(box.addButton(tl("Go On Merging"), QMessageBox::RejectRole));
    box.exec();
    return box.clickedButton() == giveUp;
}

bool MainWindow::closeMerge() {
    if (!mayDropMerge()) {
        return false;
    }
    const bool shown = isMergeShown();
    mergeOpen_ = false;
    if (shown) {
        leaveGitPage();
    } else {
        refreshDrawingTabs();
    }
    return true;
}

void MainWindow::leaveGitPage() {
    if (scriptBehind_ && scriptEditor_->current() >= 0) {
        switchToScript(scriptEditor_->current());
    } else {
        leaveScripts();
    }
}

bool MainWindow::mayWithdrawMerge() {
    QMessageBox box{
        QMessageBox::Question, tl("Withdraw the Merge"), tl("The branch and the files will be as before the merge. What you answered to the questions will be lost."), QMessageBox::NoButton, this
    };
    box.setObjectName(QStringLiteral("withdrawMerge"));
    const auto* withdraw = box.addButton(tl("Withdraw"), QMessageBox::YesRole);
    box.setDefaultButton(box.addButton(tl("Cancel"), QMessageBox::RejectRole));
    box.exec();
    return box.clickedButton() == withdraw;
}

} // namespace pongocad::ui
