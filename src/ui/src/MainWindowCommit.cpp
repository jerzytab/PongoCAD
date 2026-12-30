// COMMIT: the changes of the repository in which the drawing lies.

#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/GitVersions.hpp>
#include <pongocad/ui/HistoryPanel.hpp>
#include <pongocad/ui/MainWindow.hpp>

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
            .isTrusted = [](const QString& root) { return QSettings{}.value(kTrustedKey).toStringList().contains(root); },
            .allowPrograms = [this](const RepositoryState& state) { return allowPrograms(state); },
            .allowSending = [this](const RepositoryState& state) { return allowSending(state); },
            .askAuthor = [this](const QString& root) { return askAuthor(root); },
            .save = [this](const QStringList& paths) { return saveOpenDrawings(paths); },
            .compare = [this](const QString& path) { compareWithCommitted(path); },
            .show = [this](const QString& path, const QString& layout, const core::geometry::BoundingBox& area) {
                if (openDrawingFile(path)) {
                    showPlace(layout, area);
                }
            },
            .create = [this] { createRepositoryHere(); },
            .addServer = [this](const QString& root) { askForServer(root); },
            .committed = [this] { historyPanel_->refresh(); },
            .waiting = [this](bool any) {
                commitAction_->setIcon(CadIcons::icon(any ? CadIconId::CommitWaiting : CadIconId::Commit, 20));
            },
        },
        this
    };
    addDockWidget(Qt::RightDockWidgetArea, commitPanel_);
    commitPanel_->hide();
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, commitPanel_, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) { // files may have been changed by another program
            commitPanel_->refresh();
        }
    });
}

void MainWindow::toggleCommit() {
    if (commitPanel_->isHidden() || isBehindTab(commitPanel_)) {
        showPanel(*commitPanel_);
    } else {
        commitPanel_->hide();
        giveKeyboardToDrawing();
    }
}

void MainWindow::followRepository() {
    if (commitPanel_ == nullptr) {
        return;
    }
    QStringList unsaved;
    for (int i = 0; i < static_cast<int>(drawings_.size()); ++i) {
        if (const auto& path = drawingPath(i); path && isDrawingModified(i)) {
            unsaved << toQString(*path);
        }
    }
    commitPanel_->setDrawing(activeDocTabIndex_ >= 0 && filePath_ ? toQString(*filePath_) : QString{}, unsaved);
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

bool MainWindow::saveOpenDrawings(const QStringList& paths) {
    const int shown = activeDocTabIndex_;
    bool saved = true;
    for (const auto& path : paths) {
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
    }
    return saved;
}

void MainWindow::compareWithCommitted(const QString& path) {
    if (!openDrawingFile(path)) {
        return;
    }
    if (blockEdit_) {
        appendHistory(tl("COMPARE Close the block editor first."));
        return;
    }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    auto loaded = loadCommitted(path);
    QGuiApplication::restoreOverrideCursor();
    showComparison(std::move(loaded), tl("the last commit"), false);
}

void MainWindow::createRepositoryHere() {
    if (!filePath_) {
        return;
    }
    const QString folder = QFileInfo{toQString(*filePath_)}.absolutePath();
    const QString question = tl("Make a git repository of this folder?\n\n%1\n\nGit adds a hidden folder .git to it. Your files stay as they are.").arg(QDir::toNativeSeparators(folder));
    if (QMessageBox::question(this, tl("Create Repository"), question) != QMessageBox::Yes) {
        return;
    }
    if (const auto done = createRepository(folder); !done) {
        QMessageBox::warning(this, tl("Create Repository"), done.error());
    }
    commitPanel_->refresh();
    historyPanel_->refresh();
}

} // namespace pongocad::ui
