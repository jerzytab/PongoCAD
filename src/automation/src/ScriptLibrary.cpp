#include <pongocad/automation/ScriptLibrary.hpp>

#include <pongocad/automation/PythonFinder.hpp>

#include <pongocad/automation/LispRun.hpp>

#include "Said.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>
#include <memory>
#include <utility>

namespace pongocad::automation {

namespace {

bool samePath(const QString& a, const QString& b) {
#ifdef Q_OS_WIN
    constexpr auto kCase = Qt::CaseInsensitive;
#else
    constexpr auto kCase = Qt::CaseSensitive;
#endif
    return QDir::cleanPath(QFileInfo{a}.absoluteFilePath()).compare(QDir::cleanPath(QFileInfo{b}.absoluteFilePath()), kCase) == 0;
}

/// One word that the command line can take.
bool isCommandName(const QString& name, bool ofLisp) {
    static const QRegularExpression word{QStringLiteral("^\\p{L}[\\p{L}\\p{N}_]+$"), QRegularExpression::UseUnicodePropertiesOption};
    static const QRegularExpression looser{QStringLiteral("^[\\p{L}\\p{N}][\\p{L}\\p{N}_-]*$"), QRegularExpression::UseUnicodePropertiesOption};
    return (ofLisp ? looser : word).match(name).hasMatch();
}

} // namespace

ScriptLibrary::ScriptLibrary(QString folder, Taken builtIn, QObject* parent)
    : QObject{parent}
    , folder_{std::move(folder)}
    , builtIn_{std::move(builtIn)}
    , watcher_{new QFileSystemWatcher{this}} {
    constexpr int kSettleMs = 300; // an editor saves in several steps
    reload_.setSingleShot(true);
    reload_.setInterval(kSettleMs);
    connect(&reload_, &QTimer::timeout, this, &ScriptLibrary::loadFolder);
    connect(watcher_, &QFileSystemWatcher::directoryChanged, this, [this] { reload_.start(); });
    connect(watcher_, &QFileSystemWatcher::fileChanged, this, [this] { reload_.start(); });
}

ScriptLibrary::~ScriptLibrary() = default;

bool ScriptLibrary::isInstalled(const QString& path) const {
    return samePath(QFileInfo{path}.absolutePath(), folder_);
}

std::optional<ScriptSource> ScriptLibrary::readSource(const QString& path) {
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    return ScriptSource{QFileInfo{path}.absoluteFilePath(), file.readAll()};
}

void ScriptLibrary::loadFolder() {
    const int number = ++loading_;
    const QDir folder{folder_};
    if (!folder.exists()) {
        return;
    }
    watcher_->addPath(folder_);
    std::vector<ScriptSource> sources;
    for (const auto& entry : folder.entryInfoList({QStringLiteral("*.py"), QStringLiteral("*.lsp")}, QDir::Files, QDir::Name)) {
        watcher_->addPath(entry.absoluteFilePath());
        if (auto source = readSource(entry.absoluteFilePath())) {
            sources.push_back(std::move(*source));
        }
    }
    const auto use = [this, number](const std::vector<ScriptFile>& read) {
        if (number != loading_) {
            return;
        }
        std::vector<ScriptFile> before;
        std::ranges::copy_if(files_, std::back_inserter(before), [this](const auto& file) { return isInstalled(file.source.path); });
        std::erase_if(files_, [this](const auto& file) { return isInstalled(file.source.path); });
        for (const auto& file : read) {
            // Says only what is new since the last time.
            const bool known = std::ranges::any_of(before, [&](const auto& old) {
                return samePath(old.source.path, file.source.path) && old.source.text == file.source.text;
            });
            if (!file.error.isEmpty()) {
                emit message(QStringLiteral("%1: %2").arg(QFileInfo{file.source.path}.fileName(), file.error));
            } else {
                put(file, known);
            }
        }
        emit commandsChanged();
    };
    if (sources.empty()) {
        use({});
    } else {
        inspect(std::move(sources), use);
    }
}

void ScriptLibrary::inspect(std::vector<ScriptSource> sources, std::function<void(std::vector<ScriptFile>)> then) {
    if (std::ranges::any_of(sources, [](const auto& source) { return isLispFile(source.path); })) {
        // These need no Python; the others go on without them.
        auto all = std::make_shared<std::vector<ScriptFile>>(sources.size());
        std::vector<ScriptSource> others;
        std::vector<std::size_t> places;
        for (std::size_t i = 0; i < sources.size(); ++i) {
            if (isLispFile(sources[i].path)) {
                all->at(i) = inspectLisp(std::move(sources[i]));
            } else {
                others.push_back(std::move(sources[i]));
                places.push_back(i);
            }
        }
        if (others.empty()) {
            then(std::move(*all));
            return;
        }
        inspect(std::move(others), [all, places, then = std::move(then)](std::vector<ScriptFile> read) {
            for (std::size_t i = 0; i < places.size(); ++i) {
                all->at(places[i]) = std::move(read[i]);
            }
            then(std::move(*all));
        });
        return;
    }
    std::vector<ScriptFile> files;
    QJsonArray sent;
    for (auto& source : sources) {
        sent.append(QJsonObject{
            {QStringLiteral("path"), QDir::toNativeSeparators(source.path)},
            {QStringLiteral("source"), QString::fromLatin1(source.text)},
        });
        files.push_back(ScriptFile{std::move(source)});
    }
    const auto refuse = [then](std::vector<ScriptFile> all, const QString& why) {
        for (auto& file : all) {
            file.error = why;
        }
        then(std::move(all));
    };
    const auto python = findPython();
    if (!python) {
        refuse(
            std::move(files), said("scripts need Python 3.%1 or newer (python.org).").arg(kOldestPythonMinor)
        );
        return;
    }
    auto* process = new QProcess{this};
    connect(process, &QProcess::errorOccurred, this, [=](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            refuse(files, said("Python could not be started."));
        }
    });
    connect(process, &QProcess::finished, this, [=] {
        process->deleteLater();
        const auto read = QJsonDocument::fromJson(process->readAllStandardOutput()).object().value(QStringLiteral("done")).toArray();
        if (static_cast<std::size_t>(read.size()) != files.size()) {
            refuse(files, said("Python did not read the file. ") + QString::fromUtf8(process->readAllStandardError()).trimmed());
            return;
        }
        auto out = files;
        for (std::size_t i = 0; i < out.size(); ++i) {
            const auto found = read[static_cast<qsizetype>(i)].toObject();
            if (const auto error = found.value(QStringLiteral("error")); error.isObject()) {
                out[i].error = failureText(error.toObject());
                out[i].errorLine = error.toObject().value(QStringLiteral("line")).toInt();
            }
            for (const auto& command : found.value(QStringLiteral("commands")).toArray()) {
                out[i].commands.push_back(ScriptCommand{
                    command[QStringLiteral("name")].toString().trimmed().toUpper(), command[QStringLiteral("title")].toString()
                });
            }
        }
        then(std::move(out));
    });
    if (!startEngine(*process, *python, {{QStringLiteral("job"), QStringLiteral("scan")}, {QStringLiteral("files"), sent}})) {
        delete process;
        refuse(std::move(files), said("the pongocad library for Python could not be prepared."));
    }
}

QString ScriptLibrary::trouble(const ScriptFile& file, const QString& name) const {
    if (!isCommandName(name, isLispFile(file.source.path))) {
        return said("“%1” cannot be the name of a command: a single word of letters and digits is needed.").arg(name);
    }
    if (builtIn_(name)) {
        return said("the name %1 belongs to a command of PongoCAD. Give the command in the script another one.").arg(name);
    }
    if (const auto other = find(name)) {
        const QString its = QFileInfo{other->source.path}.fileName();
        if (its.compare(QFileInfo{file.source.path}.fileName(), Qt::CaseInsensitive) != 0) {
            return said("command %1 is already in file %2.").arg(name, its);
        }
    }
    return {};
}

void ScriptLibrary::put(const ScriptFile& file, bool quiet) {
    std::erase_if(files_, [&](const auto& other) { return samePath(other.source.path, file.source.path); });
    auto made = file;
    made.commands.clear();
    for (const auto& command : file.commands) {
        const QString why = trouble(file, command.name);
        if (why.isEmpty()) {
            for (auto& older : files_) {
                std::erase_if(older.commands, [&](const auto& its) { return its.name == command.name; });
            }
            made.commands.push_back(command);
            if (!quiet) {
                emit message(said("Command loaded: %1").arg(command.name));
            }
        } else if (!quiet) {
            emit message(QStringLiteral("%1: %2").arg(QFileInfo{file.source.path}.fileName(), why));
        }
    }
    files_.push_back(std::move(made));
}

void ScriptLibrary::add(const ScriptFile& file) {
    put(file, false);
    emit commandsChanged();
}

bool ScriptLibrary::install(const ScriptFile& file) {
    const QString path = QDir{folder_}.filePath(QFileInfo{file.source.path}.fileName());
    QSaveFile copy{path};
    if (!QDir{}.mkpath(folder_) || !copy.open(QIODevice::WriteOnly) || copy.write(file.source.text) != file.source.text.size() ||
        !copy.commit()) {
        return false;
    }
    // The one it was brought from may have been in use until now.
    std::erase_if(files_, [&](const auto& other) { return samePath(other.source.path, file.source.path); });
    auto installed = file;
    installed.source.path = QFileInfo{path}.absoluteFilePath();
    add(installed);
    watcher_->addPaths({folder_, path});
    return true;
}

void ScriptLibrary::drop(const QString& path) {
    std::erase_if(files_, [&](const auto& file) { return samePath(file.source.path, path); });
    emit commandsChanged();
}

std::optional<ScriptLibrary::Found> ScriptLibrary::find(const QString& name) const {
    for (const auto& file : files_) {
        const auto at = std::ranges::find(file.commands, name, &ScriptCommand::name);
        if (at != file.commands.end()) {
            return Found{*at, file.source};
        }
    }
    return std::nullopt;
}

std::vector<ScriptCommand> ScriptLibrary::commands() const {
    std::vector<ScriptCommand> out;
    for (const auto& file : files_) {
        out.insert(out.end(), file.commands.begin(), file.commands.end());
    }
    return out;
}

} // namespace pongocad::automation
