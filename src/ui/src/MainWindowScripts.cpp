// Scripts in Python and AutoLISP: loading, consent, and their commands.

#include <pongocad/automation/PythonFinder.hpp>
#include <pongocad/automation/ScriptRun.hpp>
#include <pongocad/automation/ScriptTool.hpp>
#include <pongocad/tools/CommandCatalog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/Plot.hpp>
#include <pongocad/ui/ScriptEditorPanel.hpp>

#include "LispDesk.hpp"
#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QPushButton>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <memory>
#include <utility>

namespace pongocad::ui {

namespace {

using automation::ScriptFile;
using automation::ScriptLibrary;
using automation::ScriptRun;
using automation::ScriptTool;

QStringList filesIn(const QMimeData* data, const QString& extension) {
    QStringList out;
    for (const QUrl& url : data->urls()) {
        if (url.isLocalFile() && url.toLocalFile().endsWith(extension, Qt::CaseInsensitive)) {
            out.append(url.toLocalFile());
        }
    }
    return out;
}

/// Python and AutoLISP.
QStringList scriptsIn(const QMimeData* data) { return filesIn(data, QStringLiteral(".py")) + filesIn(data, QStringLiteral(".lsp")); }

const QString kPackage = QStringLiteral(".pongopack");

} // namespace

void MainWindow::setupScripts() {
    setAcceptDrops(true);
    scripts_ = new ScriptLibrary{
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/scripts"),
        [](const QString& name) { return tools::findCommand(tools::standardCommands(), name.toStdString()) != nullptr; }, this
    };
    connect(scripts_, &ScriptLibrary::message, this, &MainWindow::appendHistory);
    connect(scripts_, &ScriptLibrary::commandsChanged, this, [this] {
        std::vector<CanvasWidget::OwnCommand> own;
        for (const auto& command : scripts_->commands()) {
            own.push_back({command.name, command.title});
        }
        canvasWidget_->setOwnCommands(std::move(own));
    });
    scripts_->loadFolder();
    lisp_ = new LispDesk{
        LispDesk::Window{
            .canvas = *canvasWidget_,
            .document = document_,
            .undo = undoStack_,
            .startCommand = [this](const QString& name) {
                if (!isCommandAvailable(name)) {
                    return false;
                }
                runCommand(name);
                return true;
            },
            .say = [this](const QString& line) {
                // Not as a message: "Give:" printed by a program is no question.
                if (commandDock_) {
                    commandDock_->appendHistory(line);
                }
            },
            .alert = [this](const QString& text) {
                if (tellFromLisp_) {
                    tellFromLisp_(text);
                } else {
                    QMessageBox::information(this, QStringLiteral("AutoLISP"), text);
                }
            },
            .chooseFile = [this](const lisp::FileQuestion& question) { return fileForLisp(question); },
            .ended = [this](const QString& path, const QString& problem, int line) { scriptEditor_->showEnd(path, problem, line); },
        },
        scripts_->folder(), this
    };
}

std::optional<QString> MainWindow::fileForLisp(const lisp::FileQuestion& question) {
    if (askScriptPaths_) {
        const auto paths = askScriptPaths_(question.isNew ? QStringLiteral("save") : QStringLiteral("files"));
        return paths.isEmpty() ? std::nullopt : std::optional{paths.front()};
    }
    QStringList kinds;
    for (const auto& one : QString::fromStdString(question.extensions).split(QLatin1Char{';'}, Qt::SkipEmptyParts)) {
        kinds.append(QStringLiteral("*.") + one.trimmed());
    }
    const auto filter = kinds.isEmpty() ? QString{} : QStringLiteral("%1 (%1)").arg(kinds.join(QLatin1Char{' '}));
    const auto title = QString::fromStdString(question.title);
    const auto proposed = QDir{startFolder()}.filePath(QDir::fromNativeSeparators(QString::fromStdString(question.name)));
    const auto path = question.isNew ? QFileDialog::getSaveFileName(this, title, proposed, filter)
                                     : QFileDialog::getOpenFileName(this, title, proposed, filter);
    return path.isEmpty() ? std::nullopt : std::optional{path};
}

bool MainWindow::runLisp(const QString& typed) {
    if (!typed.trimmed().startsWith(QLatin1Char{'('})) {
        return false;
    }
    if (activeDocTabIndex_ >= 0) {
        lisp_->setFile(filePath_ ? toQString(*filePath_) : QString{}, documentDisplayName());
        lisp_->evaluate(typed.trimmed());
    }
    return true;
}

void MainWindow::leaveLisp() {
    if (lisp_ != nullptr && !lisp_->isGiving()) {
        lisp_->leave();
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (!scriptsIn(event->mimeData()).isEmpty() || !filesIn(event->mimeData(), kPackage).isEmpty()) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    const QStringList scripts = scriptsIn(event->mimeData());
    const QStringList packages = filesIn(event->mimeData(), kPackage);
    event->setDropAction(Qt::CopyAction);
    event->accept();
    activateWindow();
    // After the drop is over: the program it came from waits for its end.
    QMetaObject::invokeMethod(this, [this, scripts, packages] {
        addPackages(packages);
        loadScripts(scripts);
    }, Qt::QueuedConnection);
}

MainWindow::ScriptConsent MainWindow::scriptConsent(const ScriptFile& file, const QString& reason) {
    if (askScriptConsent_) {
        return askScriptConsent_(file, reason);
    }
    const QString name = QFileInfo{file.source.path}.fileName();
    const bool plain = file.commands.empty();
    QStringList brings;
    for (const auto& command : file.commands) {
        brings.append(command.title.isEmpty() ? command.name : QStringLiteral("%1 (%2)").arg(command.name, command.title));
    }
    QString details = reason.isEmpty() ? QString{} : reason + QStringLiteral("\n\n");
    details += plain ? tl("It adds no command. It runs once, on the open drawing.")
                     : tl("Adds: %1.").arg(brings.join(QStringLiteral(", ")));
    details += automation::isLispFile(file.source.path) ? tl(
        "\n\nA program in AutoLISP can change the drawing, run commands, and read, write and delete files. Load only programs you trust."
    ) : tl(
        "\n\nA script can do the same things on the computer as any program, for example read and delete "
        "files. Load only scripts you trust."
    );
    if (!plain) {
        details += tl(
            "\n\nInstall: the command will be available every time PongoCAD starts.\nOnly Now: until the program "
            "is closed."
        );
    }

    QMessageBox box{this};
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(tl("Script"));
    box.setText((plain ? tl("Run script “%1”?") : tl("Load script “%1”?")).arg(name));
    box.setInformativeText(details);
    const auto* install = plain ? nullptr : box.addButton(tl("Install"), QMessageBox::AcceptRole);
    const auto* once = box.addButton(plain ? tl("Run") : tl("Only Now"), QMessageBox::AcceptRole);
    auto* cancel = box.addButton(tl("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() == once) {
        return ScriptConsent::Once;
    }
    return install != nullptr && box.clickedButton() == install ? ScriptConsent::Install : ScriptConsent::Cancel;
}

void MainWindow::loadScripts(const QStringList& paths, const QString& reason) {
    // On the start page there is no console to say it in.
    const auto refuse = [this](const QString& path, const QString& why) {
        QMessageBox::warning(this, tl("Script"), QStringLiteral("%1: %2").arg(QFileInfo{path}.fileName(), why));
    };
    std::vector<automation::ScriptSource> sources;
    for (const QString& path : paths) {
        if (auto source = ScriptLibrary::readSource(path)) {
            sources.push_back(std::move(*source));
        } else {
            refuse(path, tl("the file cannot be read."));
        }
    }
    if (sources.empty()) {
        return;
    }
    scripts_->inspect(std::move(sources), [this, refuse, reason](const std::vector<ScriptFile>& files) {
        for (const auto& file : files) {
            const QString& path = file.source.path;
            if (!file.error.isEmpty()) {
                refuse(path, file.error);
                continue;
            }
            if (file.commands.empty()) {
                if (files.size() > 1) {
                    refuse(path, tl("adds no command. Load such a script on its own, because it runs at once."));
                } else if (activeDocTabIndex_ < 0) {
                    refuse(path, tl("adds no command, it runs at once. Open a drawing first."));
                } else if (scripts_->isInstalled(path) || scriptConsent(file, reason) != ScriptConsent::Cancel) {
                    runScript(file.source, {});
                }
                continue;
            }
            const auto usable = [&](const auto& command) { return scripts_->trouble(file, command.name).isEmpty(); };
            if (std::ranges::none_of(file.commands, usable)) {
                refuse(path, scripts_->trouble(file, file.commands.front().name));
                continue;
            }
            const auto consent = scripts_->isInstalled(path) ? ScriptConsent::Once : scriptConsent(file, reason);
            if (consent == ScriptConsent::Once) {
                scripts_->add(file);
            } else if (consent == ScriptConsent::Install && !scripts_->install(file)) {
                refuse(path, tl("the file could not be copied to the scripts folder."));
            }
        }
    });
}

bool MainWindow::runScriptCommand(const QString& name) {
    const auto found = scripts_->find(name);
    if (!found) {
        const bool defined = activeDocTabIndex_ >= 0 && lisp_->defines(name); // by a file loaded with (load)
        if (defined) {
            lisp_->call(name);
        }
        return defined;
    }
    if (activeDocTabIndex_ < 0) {
        return true;
    }
    const auto source = ScriptLibrary::readSource(found->source.path);
    if (!source) {
        appendHistory(tl("%1: the file %2 is gone.").arg(name, found->source.path));
        return true;
    }
    if (source->text == found->source.text || scripts_->isInstalled(source->path)) {
        runScript(*source, name);
        return true;
    }
    // What was agreed to was another text.
    scripts_->inspect({*source}, [this, name](const std::vector<ScriptFile>& files) {
        const auto& file = files.front();
        if (!file.error.isEmpty()) {
            appendHistory(QStringLiteral("%1: %2").arg(QFileInfo{file.source.path}.fileName(), file.error));
            return;
        }
        const auto consent = scriptConsent(file, tl("The file has changed since it was last loaded."));
        if (consent == ScriptConsent::Cancel) {
            return;
        }
        if (consent == ScriptConsent::Install) {
            if (!scripts_->install(file)) {
                appendHistory(tl("The file could not be copied to the scripts folder."));
            }
        } else {
            scripts_->add(file);
        }
        if (const auto now = scripts_->find(name); now && activeDocTabIndex_ >= 0) {
            runScript(now->source, name);
        }
    });
    return true;
}

automation::ScriptFiles MainWindow::scriptFiles() {
    using automation::ScriptFiles;
    return {
        .open = [](const QString& path) -> std::expected<ScriptFiles::Opened, QString> {
            auto loaded = loadDrawing(toPath(path));
            if (!loaded) {
                return std::unexpected{loaded.error()};
            }
            const auto skipped = loaded->importReport ? static_cast<int>(loaded->importReport->skippedEntities) : 0;
            return ScriptFiles::Opened{std::move(loaded->document), skipped};
        },
        .save = [this](const core::model::Document& document, const QString& path) -> std::expected<void, QString> {
            if (findOpenDrawing(toPath(path)) >= 0) {
                return std::unexpected{tl("this file is open in PongoCAD. Save it with QSAVE or close it.")};
            }
            return ui::saveDrawing(document, toPath(path));
        },
        .pdf = [](const core::model::Document& document, const QString& path, std::span<const ScriptFiles::Page> pages) {
            std::vector<PlotPage> plots;
            std::ranges::transform(pages, std::back_inserter(plots), [&](const auto& page) {
                return page.model ? modelPage(document, page.sheet, page.scale) : PlotPage{page.sheet, std::nullopt};
            });
            return writePdf(path, document, plots);
        },
    };
}

QStringList MainWindow::scriptPaths(const QJsonObject& question) {
    const QString kind = question.value(QStringLiteral("kind")).toString();
    if (askScriptPaths_) {
        return askScriptPaths_(kind);
    }
    const QString title = question.value(QStringLiteral("prompt")).toString().chopped(1);
    const QString filter = question.value(QStringLiteral("filter")).toString();
    if (kind == QStringLiteral("files")) {
        return QFileDialog::getOpenFileNames(this, title, startFolder(), filter);
    }
    const QString path = kind == QStringLiteral("folder")
        ? QFileDialog::getExistingDirectory(this, title, startFolder())
        : QFileDialog::getSaveFileName(
              this, title, QDir{startFolder()}.filePath(question.value(QStringLiteral("name")).toString()), filter
          );
    return path.isEmpty() ? QStringList{} : QStringList{path};
}

void MainWindow::runScript(const automation::ScriptSource& source, const QString& command) {
    if (automation::isLispFile(source.path)) {
        lisp_->setFile(filePath_ ? toQString(*filePath_) : QString{}, documentDisplayName());
        if (commandDock_) {
            commandDock_->setCommand(command.isEmpty() ? QFileInfo{source.path}.fileName() : command);
        }
        lisp_->run(source, command);
        return;
    }
    const auto python = automation::findPython();
    if (!python) {
        appendHistory(tl("Scripts need Python 3.%1 or newer (python.org).").arg(automation::kOldestPythonMinor));
        return;
    }
    const QString name = command.isEmpty() ? QFileInfo{source.path}.fileName() : command;
    const auto selected = canvasWidget_->selectedEntityIds();
    const std::vector<core::model::EntityId> selection{selected.begin(), selected.end()};
    auto* run = new ScriptRun{document_, name.toStdString(), this};
    run->setFiles(scriptFiles(), {
        .name = QFileInfo{documentDisplayName()}.completeBaseName(),
        .path = filePath_ ? toQString(*filePath_) : QString{},
        .blockEditor = blockEdit_.has_value(),
    });

    connect(run, &ScriptRun::printed, this, [this](const QString& text) {
        // Not as a message: "Podaj:" printed by a script is no question.
        if (commandDock_) {
            commandDock_->appendHistory(text);
        }
    });
    connect(run, &ScriptRun::asked, this, [this, run](const QJsonObject& question) {
        const QString kind = question.value(QStringLiteral("kind")).toString();
        if (kind == QStringLiteral("folder") || kind == QStringLiteral("files") || kind == QStringLiteral("save")) {
            const QPointer<ScriptRun> asking{run};
            const auto paths = scriptPaths(question);
            if (paths.isEmpty()) {
                canvasWidget_->cancelActiveTool();
            } else if (asking) {
                asking->answer(QJsonArray::fromStringList(paths));
            }
            return;
        }
        canvasWidget_->updateTool([&](tools::Tool& tool, tools::ToolHost& host) { static_cast<ScriptTool&>(tool).ask(host, question); });
    });
    connect(run, &ScriptRun::finished, this, [this, run, path = source.path, revision = document_.revision()] {
        finishScript(*run, revision);
        scriptEditor_->showEnd(path, {}, 0);
    });
    const auto keptFiles = [](const ScriptRun& ending) {
        return tl("Files saved by the script before were kept (%1).").arg(ending.written().size());
    };
    connect(run, &ScriptRun::failed, this, [this, run, keptFiles, path = source.path](const QString& why, int line) {
        const QString kept = run->written().isEmpty() ? QString{} : keptFiles(*run);
        canvasWidget_->updateTool([](tools::Tool& tool, tools::ToolHost&) { static_cast<ScriptTool&>(tool).done(); });
        appendHistory(why);
        appendHistory(tl("The drawing was not changed."));
        if (!kept.isEmpty()) {
            appendHistory(kept);
        }
        scriptEditor_->showEnd(path, why, line);
    });

    // The run lives as long as its tool: Esc, another command or another
    // drawing ends them both.
    const QPointer<ScriptRun> guarded{run};
    constexpr std::size_t kMostShown = 500;
    canvasWidget_->startTool(std::make_unique<ScriptTool>(ScriptTool::Callbacks{
        [this, guarded](const QJsonValue& value) {
            if (guarded) {
                if (commandDock_) {
                    commandDock_->endQuestion();
                    canvasWidget_->setPromptOptions({});
                }
                guarded->answer(value);
            }
        },
        [guarded, keptFiles, path = source.path, editor = QPointer<ScriptEditorPanel>{scriptEditor_}, dock = QPointer<CommandLineDock>{commandDock_}] {
            if (guarded) {
                if (editor && !guarded->hasEnded()) {
                    editor->showEnd(path, tl("The program was stopped."), 0);
                }
                if (dock && !guarded->hasEnded() && !guarded->written().isEmpty()) {
                    dock->appendHistory(keptFiles(*guarded));
                }
                guarded->stop();
                guarded->deleteLater();
            }
        },
        [guarded] { return guarded ? guarded->document().added(kMostShown) : std::vector<const core::model::Entity*>{}; },
    }));
    if (commandDock_) {
        commandDock_->setCommand(name);
    }
    run->start(*python, source, command, selection);
}

void MainWindow::finishScript(ScriptRun& run, std::uint64_t revision) {
    auto changes = run.takeChanges();
    const bool same = document_.revision() == revision;
    canvasWidget_->updateTool([](tools::Tool& tool, tools::ToolHost&) { static_cast<ScriptTool&>(tool).done(); });
    if (changes == nullptr) {
        return;
    }
    if (!same) {
        appendHistory(tl("The drawing changed while the script was running, so its changes were not applied. Run it again."));
        return;
    }
    undoStack_.executeAndPush(std::move(changes), document_);
    canvasWidget_->update();
}

} // namespace pongocad::ui
