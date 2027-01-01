// Macros: small programs in AutoLISP in the folder of the scripts.

#include <pongocad/automation/Macro.hpp>
#include <pongocad/automation/ScriptLibrary.hpp>
#include <pongocad/ui/MacroDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ScriptEditorPage.hpp>

#include "LispDesk.hpp"
#include "ShortcutsPage.hpp"
#include "Translated.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

QString MainWindow::macroPath(const QString& name) const { return QDir{scripts_->folder()}.filePath(automation::macroFileName(name)); }

std::vector<automation::Macro> MainWindow::macros() const {
    std::vector<automation::Macro> out;
    for (const auto& entry : QDir{scripts_->folder()}.entryInfoList({automation::macroFileName(QStringLiteral("*"))}, QDir::Files, QDir::Name)) {
        const auto source = automation::ScriptLibrary::readSource(entry.absoluteFilePath());
        auto macro = source ? automation::macroIn(source->text) : std::nullopt;
        // A copy of the file under another name would be saved into the first one.
        if (macro && entry.fileName().compare(automation::macroFileName(macro->name), Qt::CaseInsensitive) == 0) {
            out.push_back(std::move(*macro));
        }
    }
    return out;
}

QString MainWindow::saveMacro(const automation::Macro& macro, const QString& before, const QKeySequence& keys) {
    const auto program = automation::macroProgram(macro);
    if (!program) {
        return program.error();
    }
    const automation::ScriptFile file{{macroPath(macro.name), *program}, {{macro.name, macro.title}}};
    if (const auto why = scripts_->trouble(file, macro.name); !why.isEmpty()) {
        return why;
    }
    if (macro.name != before && QFileInfo::exists(file.source.path)) {
        return tl("There already is a macro with this name.");
    }
    if (!scripts_->install(file)) {
        return tl("The file could not be copied to the scripts folder.");
    }
    auto shortcuts = program_.shortcuts;
    if (macro.name != before && !before.isEmpty()) {
        forgetMacro(before);
        shortcuts.set(before, {});
    }
    shortcuts.set(macro.name, keys.isEmpty() ? Shortcuts::Keys{} : Shortcuts::Keys{keys});
    useShortcuts(std::move(shortcuts));
    return {};
}

void MainWindow::useShortcuts(Shortcuts shortcuts) {
    auto program = program_;
    program.shortcuts = std::move(shortcuts);
    applyProgramSettings(program);
}

void MainWindow::forgetMacro(const QString& name) {
    const auto path = macroPath(name);
    if (!QFile::moveToTrash(path)) {
        QFile::remove(path);
    }
    scripts_->drop(path);
    lisp_->forget(name);
}

void MainWindow::showMacros() {
    MacroDialog dialog{
        {
            .macros = [this] { return macros(); },
            .shortcuts = [this] { return program_.shortcuts; },
            .titleOf = [this](const QString& action) {
                const auto rows = keyActionRows();
                const auto row = std::ranges::find(rows, action, &KeyActionRow::action);
                return row != rows.end() ? row->title : action;
            },
            .save = [this](const automation::Macro& macro, const QString& before, const QKeySequence& keys) { return saveMacro(macro, before, keys); },
            .remove = [this](const QString& name) {
                forgetMacro(name);
                auto shortcuts = program_.shortcuts;
                shortcuts.set(name, {});
                useShortcuts(std::move(shortcuts));
            },
            .openAsProgram = [this](const QString& name) {
                scriptEditor_->prepare();
                scriptEditor_->openFile(macroPath(name));
                switchToScript(scriptEditor_->current());
            },
        },
        this
    };
    if (dialog.exec() == QDialog::Accepted && !dialog.chosen().isEmpty()) {
        giveKeyboardToDrawing();
        recordCommand(dialog.chosen());
    }
}

} // namespace pongocad::ui
