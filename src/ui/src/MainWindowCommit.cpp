// COMMIT: the changes of the repository in which the drawing lies.

#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/GitVersions.hpp>
#include <pongocad/ui/HistoryPanel.hpp>
#include <pongocad/ui/HelpView.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ScriptEditorPage.hpp>

#include <pongocad/ui/CadIcons.hpp>

#include "MainWindowShared.hpp"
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
            .document = [this](const QString& path) -> std::optional<core::model::Document> {
                const int open = findOpenDrawing(toPath(path));
                if (open < 0) {
                    return std::nullopt;
                }
                return open == activeDocTabIndex_ ? drawing() : drawings_[static_cast<std::size_t>(open)].document;
            },
            .text = [this](const QString& path) {
                const int open = scriptEditor_->find(path);
                return open >= 0 ? std::optional{scriptEditor_->text(open)} : std::nullopt;
            },
            .openScript = [this](const QString& path) { openScript(path); },
            .isTrusted = [](const QString& root) { return QSettings{}.value(kTrustedKey).toStringList().contains(root); },
            .allowPrograms = [this](const RepositoryState& state) { return allowPrograms(state); },
            .allowSending = [this](const RepositoryState& state) { return allowSending(state); },
            .askAuthor = [this](const QString& root) { return askAuthor(root); },
            .save = [this](const QStringList& paths) { return saveOpenFiles(paths); },
            .show = [this](const QString& path, PastChange change) {
                const int open = findOpenDrawing(toPath(path));
                if ((open >= 0 && open == activeDocTabIndex_) || openDrawingFile(path)) {
                    if (isScriptShown()) {
                        switchToDrawingTab(activeDocTabIndex_);
                    }
                    historyPanel_->forgetChange();
                    showPastChange(std::move(change));
                }
            },
            .hide = [this] { hidePastChange(); },
            .saveFile = [this] { saveFileInView(); },
            .create = [this] { createRepositoryHere(); },
            .help = [this] { helpWithGit(); },
            .addServer = [this](const QString& root) { askForServer(root); },
            .committed = [this] {
                historyPanel_->refresh();
                scriptEditor_->readCommitted();
            },
            .waiting = [this](bool any) {
                commitAction_->setIcon(CadIcons::icon(any ? CadIconId::CommitWaiting : CadIconId::Commit, 20));
            },
        },
        this
    };
    addDockWidget(Qt::RightDockWidgetArea, commitPanel_);
    commitPanel_->hide();
    connect(historyPanel_, &HistoryPanel::changeShown, commitPanel_, &CommitPanel::forgetChange);
    connect(canvasWidget_, &CanvasWidget::pastChangeDropped, this, &MainWindow::forgetPastChange);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, commitPanel_, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) { // files may have been changed by another program
            commitPanel_->refresh();
            scriptEditor_->readCommitted();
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
    if (commitPanel_ == nullptr || scriptEditor_ == nullptr) {
        return;
    }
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
    commitPanel_->setFile(fileInView(), unsaved);
}

std::optional<bool> MainWindow::allowPrograms(const RepositoryState& state) {
    QMessageBox box{QMessageBox::Question, QStringLiteral("Commit"), tl("This repository has programs of its own that run with a commit. Run them only if you trust where it comes from."), QMessageBox::NoButton, this};
    box.setObjectName(QStringLiteral("allowPrograms"));
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(QStringLiteral("%1\n%2").arg(QDir::toNativeSeparators(state.root), state.runs.join(QStringLiteral(", "))));
    const auto* run = box.addButton(tl("Run Them Always"), QMessageBox::YesRole);
    auto* without = box.addButton(tl("Commit Without Them"), QMessageBox::NoRole);
    box.addButton(tl("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(without);
    box.exec();
    if (box.clickedButton() == run) {
        trust(state.root);
        return true;
    }
    return box.clickedButton() == without ? std::optional{false} : std::nullopt;
}

bool MainWindow::allowSending(const RepositoryState& state) {
    QMessageBox box{QMessageBox::Question, tl("Sending Commits"), tl("This repository names programs, or a place on this computer, that sending makes run. Go on only if you trust where it comes from."), QMessageBox::NoButton, this};
    box.setObjectName(QStringLiteral("allowSending"));
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(QStringLiteral("%1\n%2").arg(QDir::toNativeSeparators(state.root), state.sendingRuns.join(QStringLiteral(", "))));
    const auto* run = box.addButton(tl("Run Them Always"), QMessageBox::YesRole);
    box.setDefaultButton(box.addButton(tl("Cancel"), QMessageBox::RejectRole));
    box.exec();
    if (box.clickedButton() != run) {
        return false;
    }
    trust(state.root);
    return true;
}

void MainWindow::askForServer(const QString& root) {
    QString address;
    while (true) {
        bool accepted = false;
        address = QInputDialog::getText(
            this, tl("Add Server"), tl("The address of an empty repository on a server, for example https://github.com/name/drawings.git"), QLineEdit::Normal, address, &accepted
        ).trimmed();
        if (!accepted) {
            return;
        }
        const auto done = addServer(root, address);
        if (done) {
            commitPanel_->refresh();
            return;
        }
        QMessageBox::warning(this, tl("Add Server"), done.error());
    }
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
    const int shown = activeDocTabIndex_;
    const bool onScript = isScriptShown();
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
        switchToDrawingTab(shown);
        if (onScript) {
            switchToScript(scriptEditor_->current());
        }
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
    add(CadIconId::ETransmit, tl("&Send Commits"), [this] { commitPanel_->sendWaiting(); });
    addMenuItem(git, tl("&History"), QStringLiteral("HISTORY"), CadIconId::History);
    git->addAction(CadIcons::icon(CadIconId::FileCompare, 16), tl("Compare with the &Last Commit"), this, [this] { compareWithCommitted(); });
    git->addSeparator();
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
