// COMMIT: the changes of the repository in which the drawing lies.

#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/DifferencePage.hpp>
#include <pongocad/ui/GitBranches.hpp>
#include <pongocad/ui/GitVersions.hpp>
#include <pongocad/ui/HistoryPanel.hpp>
#include <pongocad/ui/HelpView.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ScriptEditorPage.hpp>

#include <pongocad/ui/CadIcons.hpp>

#include "CloneDialog.hpp"
#include "CodeColors.hpp"
#include "GitMerge.hpp"
#include "MainWindowShared.hpp"
#include "MergeDialog.hpp"
#include "MergePage.hpp"
#include "RollBackDialog.hpp"
#include "Translated.hpp"

#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QToolButton>
#include <QPushButton>
#include <QSettings>

#include <utility>

namespace pongocad::ui {

namespace {

const QString kTrustedKey = QStringLiteral("git/trustedRepositories");

void trust(const QString& root) {
    QSettings settings;
    settings.setValue(kTrustedKey, settings.value(kTrustedKey).toStringList() << root);
}

} // namespace

void MainWindow::setupCommit() {
    commitPanel_ = new CommitPanel{
        {
            .document = [this](const QString& path) { return openDocument(path); },
            .text = [this](const QString& path) { return openText(path); },
            .showDifference = [this](const QString& root, const ChangedFile& file) { showDifferenceOf(root, file); },
            .isTrusted = [](const QString& root) { return QSettings{}.value(kTrustedKey).toStringList().contains(root); },
            .allowPrograms = [this](const RepositoryState& state, bool canDoWithout) { return allowPrograms(state, canDoWithout); },
            .allowServer = [this](const RepositoryState& state) { return allowServer(state); },
            .askAuthor = [this](const QString& root) { return askAuthor(root); },
            .askAboutLarge = [this](const std::vector<ChangedFile>& files) { return askAboutLarge(files); },
            .save = [this](const QStringList& paths) { return saveOpenFiles(paths); },
            .show = [this](const QString& path, PastChange change) {
                historyPanel_->forgetChange();
                showChangeOf(path, std::move(change));
            },
            .hide = [this] { hidePastChange(); },
            .saveFile = [this] { saveFileInView(); },
            .create = [this] { createRepositoryHere(); },
            .clone = [this] { cloneRepositoryHere(); },
            .help = [this] { helpWithGit(); },
            .addServer = [this](const QString& root) { return askForServer(root); },
            .nameBranch = [this](const RepositoryState& state) { return askForBranch(state); },
            .chooseForRollBack = [this](const std::vector<ChangedFile>& files, const QString& chosen) { return askForRollBack(files, chosen, this); },
            .saveAll = [this](const QString& root) { return saveFilesOf(root); },
            .chooseMerge = [this](const RepositoryState& state, bool trusted, const QString& other) { return askForMerge(state, trusted, other, this); },
            .mayGetCommits = [this] { return mayGetCommits(); },
            .askAboutMerge = [this](std::shared_ptr<const BranchMerge> merge) { askAboutMerge(std::move(merge)); },
            .merged = [this](std::shared_ptr<const BranchMerge> merge) { showMerged(std::move(merge)); },
            .notMerged = [this](const QString& trouble) {
                if (mergeOpen_) {
                    mergePage_->showTrouble(trouble);
                }
            },
            .mayWithdrawMerge = [this] { return mayWithdrawMerge(); },
            .mergeWithdrawn = [this] { (void)closeMerge(); },
            .filesMayChange = [this] { noteOpenFiles(); },
            .filesChanged = [this](const QStringList& given) { readChangedFiles(given); },
            .committed = [this] {
                historyPanel_->refresh();
                scriptEditor_->readCommitted();
                refreshGitPage();
            },
            .waiting = [this](bool any) {
                const auto icon = CadIcons::icon(any ? CadIconId::CommitWaiting : CadIconId::Commit, 20);
                commitAction_->setIcon(icon);
                stripCommit_->setIcon(icon);
            },
        },
        this
    };
    addDockWidget(Qt::RightDockWidgetArea, commitPanel_);
    commitPanel_->hide();
    connect(historyPanel_, &HistoryPanel::changeShown, commitPanel_, &CommitPanel::forgetChange);
    connect(commitPanel_, &QDockWidget::visibilityChanged, this, [this] {
        if (commitWithScripts_ && commitPanel_->isHidden() && !commitPanel_->isFloating()) {
            scriptCommitWidth_ = commitPanel_->width();
        }
        markScriptStrip();
    });
    connect(historyPanel_, &QDockWidget::visibilityChanged, this, &MainWindow::markScriptStrip);
    connect(canvasWidget_, &CanvasWidget::pastChangeDropped, this, &MainWindow::forgetPastChange);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, commitPanel_, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) { // files may have been changed by another program
            commitPanel_->refresh();
            scriptEditor_->readCommitted();
            refreshGitPage();
        }
    });
}

void MainWindow::toggleCommit() {
    if (commitPanel_->isHidden() || isBehindTab(commitPanel_)) {
        showPanel(*commitPanel_);
    } else {
        commitPanel_->hide();
        if (isScriptShown()) {
            scriptEditor_->giveKeyboard();
        } else {
            giveKeyboardToDrawing();
        }
    }
}

void MainWindow::followRepository() {
    if (commitPanel_ != nullptr && scriptEditor_ != nullptr) {
        commitPanel_->setFile(fileInView(), unsavedFiles());
    }
}

QStringList MainWindow::unsavedFiles() const {
    QStringList unsaved;
    for (int i = 0; i < static_cast<int>(drawings_.size()); ++i) {
        if (const auto& path = drawingPath(i); path && isDrawingModified(i)) {
            unsaved << toQString(*path);
        }
    }
    for (int i = 0; i < scriptEditor_->count(); ++i) {
        if (const auto path = scriptEditor_->path(i); !path.isEmpty() && scriptEditor_->isModified(i)) {
            unsaved << path;
        }
    }
    return unsaved;
}

std::optional<bool> MainWindow::allowPrograms(const RepositoryState& state, bool canDoWithout) {
    QMessageBox box{QMessageBox::Question, QStringLiteral("Commit"), tl("This repository has programs of its own that git runs with this. Run them only if you trust where it comes from."), QMessageBox::NoButton, this};
    box.setObjectName(QStringLiteral("allowPrograms"));
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(QStringLiteral("%1\n%2").arg(QDir::toNativeSeparators(state.root), state.runs.join(QStringLiteral(", "))));
    const auto* run = box.addButton(tl("Run Them Always"), QMessageBox::YesRole);
    auto* without = canDoWithout ? box.addButton(tl("Go On Without Them"), QMessageBox::NoRole) : nullptr;
    auto* cancel = box.addButton(tl("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(canDoWithout ? without : cancel);
    box.exec();
    if (box.clickedButton() == run) {
        trust(state.root);
        return true;
    }
    return without != nullptr && box.clickedButton() == without ? std::optional{false} : std::nullopt;
}

bool MainWindow::allowServer(const RepositoryState& state) {
    QMessageBox box{QMessageBox::Question, tl("Repository on a Server"), tl("This repository names programs, or a place on this computer, that git uses to talk to the server. Go on only if you trust where it comes from."), QMessageBox::NoButton, this};
    box.setObjectName(QStringLiteral("allowServer"));
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(QStringLiteral("%1\n%2").arg(QDir::toNativeSeparators(state.root), state.serverRuns.join(QStringLiteral(", "))));
    const auto* run = box.addButton(tl("Run Them Always"), QMessageBox::YesRole);
    box.setDefaultButton(box.addButton(tl("Cancel"), QMessageBox::RejectRole));
    box.exec();
    if (box.clickedButton() != run) {
        return false;
    }
    trust(state.root);
    return true;
}

CommitPanel::LargeFiles MainWindow::askAboutLarge(const std::vector<ChangedFile>& files) {
    QStringList names;
    for (const auto& file : files) {
        names << QDir::toNativeSeparators(file.name);
    }
    QMessageBox box{QMessageBox::Warning, tl("Large Files"), tl("GitHub and most other servers do not take files over 100 MB. Once such a file is in a commit, nothing can be pushed until it is taken out of the history."), QMessageBox::NoButton, this};
    box.setObjectName(QStringLiteral("largeFiles"));
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(names.join(QLatin1Char{'\n'}));
    auto* without = box.addButton(tl("Commit Without Them"), QMessageBox::AcceptRole);
    const auto* with = box.addButton(tl("Commit Anyway"), QMessageBox::DestructiveRole);
    box.addButton(tl("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(without);
    box.exec();
    using enum CommitPanel::LargeFiles;
    return box.clickedButton() == without ? LeaveOut : box.clickedButton() == with ? Commit : Cancel;
}

bool MainWindow::mayGetCommits() {
    QMessageBox box{
        QMessageBox::Question, tl("Repository on a Server"), tl("Somebody has pushed new commits to the server, so yours were not pushed. Get theirs and merge them with yours? Then you can push again."), QMessageBox::NoButton, this
    };
    box.setObjectName(QStringLiteral("mayGetCommits"));
    auto* get = box.addButton(tl("Get and Merge"), QMessageBox::YesRole);
    box.addButton(tl("Not Now"), QMessageBox::RejectRole);
    box.setDefaultButton(get);
    box.exec();
    return box.clickedButton() == get;
}

bool MainWindow::askForServer(const QString& root) {
    QString address;
    while (true) {
        bool accepted = false;
        address = QInputDialog::getText(
            this, tl("Add Server"), tl("The address of your repository on a server, for example https://github.com/name/drawings.git. Make it there first, best an empty one."), QLineEdit::Normal, address, &accepted
        ).trimmed();
        if (!accepted) {
            return false;
        }
        const auto done = addServer(root, address);
        if (done) {
            commitPanel_->refresh();
            return true;
        }
        QMessageBox::warning(this, tl("Add Server"), done.error());
    }
}

std::optional<QString> MainWindow::askForBranch(const RepositoryState& state) {
    QString name;
    while (true) {
        bool accepted = false;
        name = QInputDialog::getText(
            this, tl("New Branch"), tl("The branch begins with the last commit of %1, and your changes go with you. Its name, for example variant-2:").arg(state.branch), QLineEdit::Normal, name, &accepted
        ).trimmed();
        if (!accepted) {
            return std::nullopt;
        }
        const auto trouble = troubleWithBranch(state, name);
        if (trouble.isEmpty()) {
            return name;
        }
        QMessageBox::warning(this, tl("New Branch"), trouble);
    }
}

bool MainWindow::saveFilesOf(const QString& root) {
    QStringList paths;
    QStringList names;
    for (const auto& path : unsavedFiles()) {
        const auto name = QDir{root}.relativeFilePath(QFileInfo{path}.canonicalFilePath());
        if (!name.startsWith(QStringLiteral("..")) && !QDir::isAbsolutePath(name)) {
            paths << path;
            names << QDir::toNativeSeparators(name);
        }
    }
    if (paths.isEmpty()) {
        return true;
    }
    QMessageBox box{QMessageBox::Question, QStringLiteral("Git"), tl("These files have unsaved changes. Save them first?"), QMessageBox::NoButton, this};
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(names.join(QLatin1Char{'\n'}));
    const auto* save = box.addButton(tl("Save"), QMessageBox::YesRole);
    box.addButton(tl("Cancel"), QMessageBox::RejectRole);
    box.exec();
    return box.clickedButton() == save && saveOpenFiles(paths);
}

bool MainWindow::askAuthor(const QString& root) {
    if (knowsAuthor(root)) {
        return true;
    }
    QDialog dialog{this};
    dialog.setObjectName(QStringLiteral("commitAuthor"));
    dialog.setWindowTitle(tl("Author of Commits"));
    auto* form = new QFormLayout{&dialog};
    auto* about = new QLabel{tl("Git writes these with each commit, and everyone who gets the repository can read them. They are kept for this repository."), &dialog};
    about->setWordWrap(true);
    form->addRow(about);
    auto* name = new QLineEdit{&dialog};
    name->setObjectName(QStringLiteral("authorName"));
    form->addRow(tl("Name:"), name);
    auto* address = new QLineEdit{&dialog};
    address->setObjectName(QStringLiteral("authorAddress"));
    form->addRow(tl("E-mail address:"), address);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    form->addRow(buttons);
    const auto update = [=] { buttons->button(QDialogButtonBox::Ok)->setEnabled(!name->text().trimmed().isEmpty() && !address->text().trimmed().isEmpty()); };
    connect(name, &QLineEdit::textChanged, &dialog, update);
    connect(address, &QLineEdit::textChanged, &dialog, update);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    update();
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }
    if (const auto done = setAuthor(root, name->text().trimmed(), address->text().trimmed()); !done) {
        QMessageBox::warning(this, QStringLiteral("Commit"), done.error());
        return false;
    }
    return true;
}

void MainWindow::forgetPastChange() {
    historyPanel_->forgetChange();
    commitPanel_->forgetChange();
}

bool MainWindow::saveOpenFiles(const QStringList& paths) {
    const auto goBack = wayBack();
    const int shown = activeDocTabIndex_;
    bool saved = true;
    for (const auto& path : paths) {
        if (const int script = scriptEditor_->find(path); script >= 0) {
            if (scriptEditor_->isModified(script) && !scriptEditor_->save(script, false)) {
                saved = false;
                break;
            }
            continue;
        }
        const int open = findOpenDrawing(toPath(path));
        if (open < 0 || !isDrawingModified(open)) {
            continue;
        }
        if (open != activeDocTabIndex_) {
            switchToDrawingTab(open);
        }
        if (!saveDrawing()) {
            saved = false;
            break; // stays, to be seen
        }
    }
    if (saved && shown >= 0 && shown != activeDocTabIndex_) {
        goBack();
    }
    return saved;
}

void MainWindow::addGitMenu(QMenu* menu) {
    auto* git = menu->addMenu(QStringLiteral("&Git"));
    // The panel says why something cannot be done.
    const auto add = [&](CadIconId icon, const QString& text, auto action) {
        git->addAction(CadIcons::icon(icon, 16), text, this, [this, action] {
            showPanel(*commitPanel_);
            action();
        });
    };
    addMenuItem(git, QStringLiteral("Co&mmit"), QStringLiteral("COMMIT"), CadIconId::Commit);
    add(CadIconId::Fetch, tl("&Get and Merge from the Server..."), [this] { commitPanel_->getCommits(); });
    add(CadIconId::Push, tl("&Push Commits"), [this] { commitPanel_->sendWaiting(); });
    add(CadIconId::Merge, tl("&Merge Changes..."), [this] { commitPanel_->mergeBranches(); });
    add(CadIconId::RollBack, tl("&Withdraw the Merge..."), [this] { commitPanel_->withdrawMerge(); });
    addMenuItem(git, tl("&History"), QStringLiteral("HISTORY"), CadIconId::History);
    git->addAction(CadIcons::icon(CadIconId::FileCompare, 16), tl("Compare with the &Last Commit"), this, [this] { compareWithCommitted(); });
    git->addSeparator();
    git->addAction(CadIcons::icon(CadIconId::Fetch, 16), tl("Get a Pro&ject from a Server..."), this, &MainWindow::cloneRepositoryHere);
    add(CadIconId::VersionCommit, tl("Create &Repository..."), [this] { createRepositoryHere(); });
    add(CadIconId::VersionCommit, tl("&Add Server..."), [this] { commitPanel_->askForServer(); });
}

void MainWindow::compareWithCommitted() {
    if (activeDocTabIndex_ < 0 || !filePath_ || !canHaveVersions(toQString(*filePath_))) {
        showPanel(*commitPanel_); // it says why not
        return;
    }
    if (blockEdit_) {
        appendHistory(tl("COMPARE Close the block editor first."));
        return;
    }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    auto loaded = loadCommitted(toQString(*filePath_));
    QGuiApplication::restoreOverrideCursor();
    showComparison(std::move(loaded), tl("the last commit"), false);
}

void MainWindow::saveFileInView() {
    if (isScriptShown()) {
        (void)scriptEditor_->save(scriptEditor_->current(), false);
    } else if (activeDocTabIndex_ >= 0) {
        saveDrawing();
    }
}

void MainWindow::helpWithGit() {
    helpView_->showCommand(QStringLiteral("COMMIT"));
    showHelpPanel();
}

void MainWindow::shareRepositoryHere() {
    const QString folder = QFileInfo{fileInView()}.absolutePath();
    if (createRepositoryHere()) {
        showPanel(*commitPanel_);
        askForServer(folder);
    }
}

void MainWindow::cloneRepositoryHere() {
    if (!hasGit()) {
        QMessageBox::information(this, tl("Get a Project from a Server"), tl("Git is not installed on this computer. You get it from git-scm.com/downloads."));
        return;
    }
    const auto chosen = askForClone(startFolder(), this);
    if (!chosen) {
        return;
    }
    for (const auto& path : *chosen) {
        isScriptFile(path) ? openScript(path) : static_cast<void>(openDrawingFile(path));
    }
    if (!chosen->isEmpty()) {
        showPanel(*commitPanel_);
    }
}

bool MainWindow::createRepositoryHere() {
    const QString path = fileInView();
    if (path.isEmpty()) {
        return false;
    }
    if (canHaveVersions(path)) {
        QMessageBox::information(this, tl("Create Repository"), tl("This file is in a git repository already."));
        return false;
    }
    const QString folder = QFileInfo{path}.absolutePath();
    const QString question = tl("Make a git repository of this folder?\n\n%1\n\nGit adds a hidden folder .git to it. Your files stay as they are.").arg(QDir::toNativeSeparators(folder));
    if (QMessageBox::question(this, tl("Create Repository"), question) != QMessageBox::Yes) {
        return false;
    }
    const auto done = createRepository(folder);
    if (!done) {
        QMessageBox::warning(this, tl("Create Repository"), done.error());
    }
    commitPanel_->refresh();
    historyPanel_->refresh();
    return done.has_value();
}

} // namespace pongocad::ui
