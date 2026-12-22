// Scripts in Python: loading, consent, and their commands.

#include <microcad/automation/PythonFinder.hpp>
#include <microcad/automation/ScriptRun.hpp>
#include <microcad/automation/ScriptTool.hpp>
#include <microcad/tools/CommandCatalog.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/CommandLineDock.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QPushButton>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <memory>
#include <utility>

namespace microcad::ui {

namespace {

using automation::ScriptFile;
using automation::ScriptLibrary;
using automation::ScriptRun;
using automation::ScriptTool;

QStringList scriptsIn(const QMimeData* data) {
    QStringList out;
    for (const QUrl& url : data->urls()) {
        if (url.isLocalFile() && url.toLocalFile().endsWith(QStringLiteral(".py"), Qt::CaseInsensitive)) {
            out.append(url.toLocalFile());
        }
    }
    return out;
}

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
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (!scriptsIn(event->mimeData()).isEmpty()) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    const QStringList paths = scriptsIn(event->mimeData());
    event->setDropAction(Qt::CopyAction);
    event->accept();
    activateWindow();
    // After the drop is over: the program it came from waits for its end.
    QMetaObject::invokeMethod(this, [this, paths] { loadScripts(paths); }, Qt::QueuedConnection);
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
    details += plain ? QStringLiteral("Nie dodaje polecenia. Wykona się raz, na otwartym rysunku.")
                     : QStringLiteral("Dodaje: %1.").arg(brings.join(QStringLiteral(", ")));
    details += QStringLiteral(
        "\n\nSkrypt może zrobić na komputerze to samo co każdy program, na przykład czytać i usuwać pliki. "
        "Wczytuj tylko skrypty, którym ufasz."
    );
    if (!plain) {
        details += QStringLiteral(
            "\n\nZainstaluj: polecenie będzie dostępne po każdym uruchomieniu MicroCAD-a.\n"
            "Tylko teraz: do zamknięcia programu."
        );
    }

    QMessageBox box{this};
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(QStringLiteral("Skrypt"));
    box.setText((plain ? QStringLiteral("Uruchomić skrypt „%1”?") : QStringLiteral("Wczytać skrypt „%1”?")).arg(name));
    box.setInformativeText(details);
    const auto* install = plain ? nullptr : box.addButton(QStringLiteral("Zainstaluj"), QMessageBox::AcceptRole);
    const auto* once = box.addButton(plain ? QStringLiteral("Uruchom") : QStringLiteral("Tylko teraz"), QMessageBox::AcceptRole);
    auto* cancel = box.addButton(QStringLiteral("Anuluj"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() == once) {
        return ScriptConsent::Once;
    }
    return install != nullptr && box.clickedButton() == install ? ScriptConsent::Install : ScriptConsent::Cancel;
}

void MainWindow::loadScripts(const QStringList& paths) {
    // On the start page there is no console to say it in.
    const auto refuse = [this](const QString& path, const QString& why) {
        QMessageBox::warning(this, QStringLiteral("Skrypt"), QStringLiteral("%1: %2").arg(QFileInfo{path}.fileName(), why));
    };
    std::vector<automation::ScriptSource> sources;
    for (const QString& path : paths) {
        if (auto source = ScriptLibrary::readSource(path)) {
            sources.push_back(std::move(*source));
        } else {
            refuse(path, QStringLiteral("nie można odczytać pliku."));
        }
    }
    if (sources.empty()) {
        return;
    }
    scripts_->inspect(std::move(sources), [this, refuse](const std::vector<ScriptFile>& files) {
        for (const auto& file : files) {
            const QString& path = file.source.path;
            if (!file.error.isEmpty()) {
                refuse(path, file.error);
                continue;
            }
            if (file.commands.empty()) {
                if (files.size() > 1) {
                    refuse(path, QStringLiteral("nie dodaje polecenia. Taki skrypt wczytaj osobno, bo od razu się wykona."));
                } else if (activeDocTabIndex_ < 0) {
                    refuse(path, QStringLiteral("nie dodaje polecenia, tylko od razu się wykonuje. Otwórz najpierw rysunek."));
                } else if (scripts_->isInstalled(path) || scriptConsent(file, {}) != ScriptConsent::Cancel) {
                    runScript(file.source, {});
                }
                continue;
            }
            const auto usable = [&](const auto& command) { return scripts_->trouble(file, command.name).isEmpty(); };
            if (std::ranges::none_of(file.commands, usable)) {
                refuse(path, scripts_->trouble(file, file.commands.front().name));
                continue;
            }
            const auto consent = scripts_->isInstalled(path) ? ScriptConsent::Once : scriptConsent(file, {});
            if (consent == ScriptConsent::Once) {
                scripts_->add(file);
            } else if (consent == ScriptConsent::Install && !scripts_->install(file)) {
                refuse(path, QStringLiteral("nie udało się skopiować pliku do folderu skryptów."));
            }
        }
    });
}

bool MainWindow::runScriptCommand(const QString& name) {
    const auto found = scripts_->find(name);
    if (!found) {
        return false;
    }
    if (activeDocTabIndex_ < 0) {
        return true;
    }
    const auto source = ScriptLibrary::readSource(found->source.path);
    if (!source) {
        appendHistory(QStringLiteral("%1: nie ma już pliku %2.").arg(name, found->source.path));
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
        const auto consent = scriptConsent(file, QStringLiteral("Plik zmienił się od ostatniego wczytania."));
        if (consent == ScriptConsent::Cancel) {
            return;
        }
        if (consent == ScriptConsent::Install) {
            if (!scripts_->install(file)) {
                appendHistory(QStringLiteral("Nie udało się skopiować pliku do folderu skryptów."));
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

void MainWindow::runScript(const automation::ScriptSource& source, const QString& command) {
    const auto python = automation::findPython();
    if (!python) {
        appendHistory(QStringLiteral("Do skryptów potrzebny jest Python 3.%1 lub nowszy (python.org).").arg(automation::kOldestPythonMinor));
        return;
    }
    const QString name = command.isEmpty() ? QFileInfo{source.path}.fileName() : command;
    const auto selected = canvasWidget_->selectedEntityIds();
    const std::vector<core::model::EntityId> selection{selected.begin(), selected.end()};
    auto* run = new ScriptRun{document_, name.toStdString(), this};

    connect(run, &ScriptRun::printed, this, [this](const QString& text) {
        // Not as a message: "Podaj:" printed by a script is no question.
        if (commandDock_) {
            commandDock_->appendHistory(text);
        }
    });
    connect(run, &ScriptRun::asked, this, [this](const QJsonObject& question) {
        canvasWidget_->updateTool([&](tools::Tool& tool, tools::ToolHost& host) { static_cast<ScriptTool&>(tool).ask(host, question); });
    });
    connect(run, &ScriptRun::finished, this, [this, run, revision = document_.revision()] { finishScript(*run, revision); });
    connect(run, &ScriptRun::failed, this, [this](const QString& why) {
        canvasWidget_->updateTool([](tools::Tool& tool, tools::ToolHost&) { static_cast<ScriptTool&>(tool).done(); });
        appendHistory(why);
        appendHistory(QStringLiteral("Rysunek został bez zmian."));
    });

    // The run lives as long as its tool: Esc, another command or another
    // drawing ends them both.
    const QPointer<ScriptRun> guarded{run};
    constexpr std::size_t kMostShown = 500;
    canvasWidget_->startTool(std::make_unique<ScriptTool>(ScriptTool::Callbacks{
        [guarded](const QJsonValue& value) {
            if (guarded) {
                guarded->answer(value);
            }
        },
        [guarded] {
            if (guarded) {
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
        appendHistory(QStringLiteral("Rysunek zmienił się w trakcie działania skryptu, więc zmian ze skryptu nie wprowadzono. Uruchom go jeszcze raz."));
        return;
    }
    undoStack_.executeAndPush(std::move(changes), document_);
    canvasWidget_->update();
}

} // namespace microcad::ui
