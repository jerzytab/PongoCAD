// The script editor beside the drawing.

#include <pongocad/automation/ScriptLibrary.hpp>
#include <pongocad/ui/DifferencePage.hpp>
#include "MergePage.hpp"
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/HistoryPanel.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/GitVersions.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ScriptEditorPage.hpp>

#include "Translated.hpp"

#include <QCursor>
#include <QDir>
#include <QFileInfo>
#include <QLayout>
#include <QMenu>
#include <QMessageBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QToolBar>
#include <QToolButton>

#include <utility>

namespace pongocad::ui {

void MainWindow::setupScriptEditor() {
    scriptEditor_ = new ScriptEditorPage{
        {
            .run = [this](const automation::ScriptSource& source, bool isOwn) { runFromEditor(source, isOwn); },
            .stop = [this] { canvasWidget_->cancelActiveTool(); },
            .install = [this](const QString& path) { loadScripts({path}); },
            .leave = [this] { leaveScripts(); },
            .show = [this] { switchToScript(scriptEditor_->current()); },
            .check = [this](const automation::ScriptSource& source, std::function<void(const QString&, int)> then) {
                scripts_->inspect({source}, [then = std::move(then)](const std::vector<automation::ScriptFile>& files) { then(files.front().error, files.front().errorLine); });
            },
            .takeBottom = [this] { return takeBottom(); },
            .bottomChanged = [this] { markScriptStrip(); },
            .closed = [this](int index) { tabOrder_.erase(tabOrder_.begin() + tabFor(TabKind::Script, index) - 1); },
            .changed = [this] { followScripts(); },
            .newCopy = [this] { return ProgramSettings::load().autosaveMinutes > 0 ? toQString(newCopyFile(ScriptEditorPage::kCopySuffix)) : QString{}; },
        },
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QStringLiteral("/PongoCAD"), centralStack_
    };
    centralStack_->addWidget(scriptEditor_);
    setupScriptStrip();
}

void MainWindow::setupScriptStrip() {
    scriptStrip_ = new QToolBar{tl("Panels of the script editor"), this};
    scriptStrip_->setObjectName(QStringLiteral("ScriptStrip"));
    scriptStrip_->setMovable(false);
    scriptStrip_->setContextMenuPolicy(Qt::PreventContextMenu);
    scriptStrip_->setIconSize({20, 20});
    const auto add = [this](CadIconId icon, const QString& tip, const char* name, auto pressed) {
        auto* out = new QToolButton{scriptStrip_};
        out->setObjectName(QLatin1String{name});
        out->setIcon(CadIcons::icon(icon, 20));
        out->setToolTip(tip);
        out->setAutoRaise(true);
        out->setCheckable(true);
        out->setFocusPolicy(Qt::NoFocus);
        connect(out, &QToolButton::clicked, this, [this, pressed] {
            pressed();
            markScriptStrip(); // the click itself has changed the button
        });
        scriptStrip_->addWidget(out);
        return out;
    };
    using Bottom = ScriptEditorPage::Bottom;
    stripCommit_ = add(CadIconId::Commit, tl("Changes in the repository, and a commit"), "scriptCommit", [this] { toggleCommit(); });
    auto* gap = new QWidget{scriptStrip_};
    gap->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    scriptStrip_->addWidget(gap);
    stripTerminal_ = add(CadIconId::Terminal, tl("Terminal (Alt+F12)"), "scriptTerminal", [this] { scriptEditor_->toggleBottom(Bottom::Terminal); });
    stripErrors_ = add(CadIconId::Errors, tl("Errors in the open scripts"), "scriptErrorsShown", [this] { scriptEditor_->toggleBottom(Bottom::Errors); });
    stripHistory_ = add(CadIconId::History, tl("History: the commits of the repository"), "scriptHistory", [this] { toggleHistory(); });
    const auto bar = [this](const QString& title, const char* name, QWidget* content) {
        auto* out = new QToolBar{title, this};
        out->setObjectName(QLatin1String{name});
        out->setMovable(false);
        out->setContextMenuPolicy(Qt::PreventContextMenu);
        content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        out->addWidget(content);
        return out;
    };
    scriptTools_ = bar(tl("Tools of the script editor"), "ScriptTools", scriptEditor_->tools());
    scriptState_ = bar(tl("State of the script editor"), "ScriptState", scriptEditor_->state());
    removeScriptBars();
}

/// Arrangements of drawings do not know them.
void MainWindow::removeScriptBars() {
    removeToolBar(scriptStrip_);
    removeToolBar(scriptTools_);
    removeToolBar(scriptState_);
}

void MainWindow::markScriptStrip() {
    if (commitPanel_ == nullptr || historyPanel_ == nullptr || scriptStrip_ == nullptr) {
        return;
    }
    using Bottom = ScriptEditorPage::Bottom;
    stripCommit_->setChecked(!commitPanel_->isHidden());
    stripTerminal_->setChecked(scriptEditor_->bottom() == Bottom::Terminal);
    stripErrors_->setChecked(scriptEditor_->bottom() == Bottom::Errors);
    stripErrors_->setIcon(CadIcons::icon(scriptEditor_->hasErrors() ? CadIconId::ErrorsFound : CadIconId::Errors, 20));
    stripHistory_->setChecked(!historyPanel_->isHidden());
}

int MainWindow::takeBottom() {
    if (historyPanel_->isHidden() || historyPanel_->isFloating() || dockWidgetArea(historyPanel_) != Qt::BottomDockWidgetArea) {
        return 0;
    }
    const int height = historyPanel_->height();
    historyPanel_->hide();
    layout()->activate(); // so that the editor has its new size
    return height;
}

void MainWindow::arrangeScriptPanels() {
    if (commitPanel_ == nullptr || historyPanel_ == nullptr || scriptStrip_ == nullptr) {
        return;
    }
    const bool withScripts = isScriptShown() || (isDifferenceShown() && scriptBehind_);
    if (withScripts && toolBarArea(scriptStrip_) == Qt::NoToolBarArea) {
        addToolBar(Qt::LeftToolBarArea, scriptStrip_);
        addToolBar(Qt::TopToolBarArea, scriptTools_);
        addToolBar(Qt::BottomToolBarArea, scriptState_);
    }
    scriptStrip_->setVisible(withScripts);
    scriptTools_->setVisible(isScriptShown());
    scriptState_->setVisible(isScriptShown());
    if (withScripts != commitWithScripts_ && !isMergeShown()) { // a merge comes from both, and leaves the panel where it is
        if (commitWithScripts_) {
            rememberScriptCommit();
        }
        commitWithScripts_ = withScripts;
        moveCommitPanel(withScripts ? scriptCommitArea_ : commitArea_);
    }
    if (isScriptShown() && !historyPanel_->isHidden() && !historyPanel_->isFloating() && dockWidgetArea(historyPanel_) == Qt::BottomDockWidgetArea) {
        scriptEditor_->showBottom(ScriptEditorPage::Bottom::None); // there is one place
    }
    markScriptStrip();
}

void MainWindow::rememberScriptCommit() {
    if (commitPanel_->isFloating()) {
        return;
    }
    scriptCommitArea_ = dockWidgetArea(commitPanel_);
    if (!commitPanel_->isHidden()) {
        scriptCommitWidth_ = commitPanel_->width();
    }
}

void MainWindow::moveCommitPanel(Qt::DockWidgetArea area) {
    if (commitPanel_->isFloating() || dockWidgetArea(commitPanel_) == area) {
        return;
    }
    const bool hidden = commitPanel_->isHidden();
    const int width = commitWithScripts_ ? scriptCommitWidth_ : commitPanel_->width();
    addDockWidget(area, commitPanel_);
    commitPanel_->setVisible(!hidden);
    if (!hidden) {
        resizeDocks({commitPanel_}, {width}, Qt::Horizontal);
    }
}

void MainWindow::toggleScriptEditor() {
    if (isScriptShown()) {
        leaveScripts();
        return;
    }
    scriptEditor_->prepare();
    switchToScript(scriptEditor_->current());
}

void MainWindow::switchToScript(int index) {
    if (index < 0 || index >= scriptEditor_->count()) {
        return;
    }
    canvasWidget_->finishTextEditing();
    centralStack_->setCurrentWidget(scriptEditor_);
    showDrawingControls(false);
    scriptEditor_->setCurrent(index); // brings the tabs and the title in step
    scriptEditor_->giveKeyboard();
}

bool MainWindow::isScriptShown() const { return scriptEditor_ != nullptr && centralStack_->currentWidget() == scriptEditor_; }

void MainWindow::followScripts() {
    if (!isScriptShown() || scriptEditor_->count() > 0) {
        updateDocumentTitle();
    } else {
        leaveScripts();
    }
}

void MainWindow::leaveScripts() {
    if (activeDocTabIndex_ >= 0) {
        switchToDrawingTab(activeDocTabIndex_);
    } else {
        switchToStartTab();
    }
}

void MainWindow::endScript(const QString& path, const QString& problem, int line, bool stopped) {
    using End = ScriptEditorPage::End;
    const bool fromEditor = std::exchange(editorRun_, {}) == path;
    scriptEditor_->showEnd(path, stopped ? End::Stopped : problem.isEmpty() ? End::Done : End::Failed, problem, line);
    if (fromEditor && !stopped && !problem.isEmpty()) {
        switchToScript(scriptEditor_->current());
    }
}

void MainWindow::openScript(const QString& path) {
    scriptEditor_->prepare();
    scriptEditor_->openFile(path);
    switchToScript(scriptEditor_->current());
}

bool MainWindow::openScriptVersion(const QString& path, const DrawingVersion& version) {
    const auto bytes = versionOfFile(path, version);
    if (!bytes) {
        QMessageBox::warning(this, tl("The script cannot be opened"), bytes.error());
        return false;
    }
    const QFileInfo file{path};
    // Under another name: saving must not write an old version over the script.
    const QString name = QStringLiteral("%1 (%2).%3").arg(file.completeBaseName(), version.date.toString(QStringLiteral("yyyy-MM-dd HH.mm")), file.suffix());
    scriptEditor_->prepare();
    scriptEditor_->openCopy(file.dir().filePath(name), *bytes);
    return true;
}

QString MainWindow::fileInView() const {
    if (isMergeShown()) {
        return mergePage_->path(); // the drawing behind may lie in another repository
    }
    if ((isScriptShown() || (isDifferenceShown() && scriptBehind_)) && scriptEditor_->current() >= 0) {
        return scriptEditor_->path(scriptEditor_->current());
    }
    if (activeDocTabIndex_ < 0 && isDifferenceShown()) {
        return differencePage_->path();
    }
    return activeDocTabIndex_ >= 0 && filePath_ ? toQString(*filePath_) : QString{};
}

std::optional<QString> MainWindow::chosenCommand(const automation::ScriptFile& file) {
    if (file.commands.size() == 1) {
        return file.commands.front().name;
    }
    QMenu menu{this};
    for (const auto& command : file.commands) {
        menu.addAction(command.title.isEmpty() ? command.name : QStringLiteral("%1 (%2)").arg(command.name, command.title))->setData(command.name);
    }
    const auto* chosen = menu.exec(QCursor::pos());
    return chosen != nullptr ? std::optional{chosen->data().toString()} : std::nullopt;
}

bool MainWindow::mayRun(const automation::ScriptFile& file) {
    const auto& path = file.source.path;
    if (scripts_->isInstalled(path) || trustedScripts_.contains(path)) {
        return true;
    }
    const auto consent = scriptConsent(file, {});
    if (consent == ScriptConsent::Cancel) {
        return false;
    }
    trustedScripts_ << path;
    return true;
}

void MainWindow::runFromEditor(const automation::ScriptSource& source, bool isOwn) {
    if (activeDocTabIndex_ < 0) {
        scriptEditor_->showMessage(tl("Open a drawing first."));
        return;
    }
    scripts_->inspect({source}, [this, isOwn](const std::vector<automation::ScriptFile>& files) {
        const auto& file = files.front();
        if (!file.error.isEmpty()) {
            appendHistory(file.error);
            scriptEditor_->showEnd(file.source.path, ScriptEditorPage::End::Failed, file.error, file.errorLine);
            return;
        }
        if (activeDocTabIndex_ < 0) {
            return;
        }
        if (!isOwn && !mayRun(file)) {
            scriptEditor_->showMessage({});
            return;
        }
        switchToDrawingTab(activeDocTabIndex_); // for the questions of the script, and its result
        const auto command = file.commands.empty() ? std::optional{QString{}} : chosenCommand(file);
        if (!command) {
            scriptEditor_->showMessage({});
            return;
        }
        editorRun_ = file.source.path;
        runScript(file.source, *command);
    });
}

} // namespace pongocad::ui
