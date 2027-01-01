#include <pongocad/automation/ScriptRun.hpp>

#include "Said.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>

#include <utility>

namespace pongocad::automation {

namespace {

constexpr int kProtocol = 1;

QByteArray contentOf(const QString& path) {
    QFile file{path};
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

/// In a fixed place, so that an editor can be shown the package too.
std::optional<QString> engineFolder() {
    const QDir folder{QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/python")};
    for (const QString& name :
         {QStringLiteral("run_script.py"), QStringLiteral("pongocad/__init__.py"), QStringLiteral("pongocad/_engine.py")}) {
        const auto content = contentOf(QStringLiteral(":/automation/") + name);
        const QString path = folder.filePath(name);
        if (contentOf(path) == content) {
            continue;
        }
        QSaveFile file{path};
        if (!QDir{}.mkpath(QFileInfo{path}.path()) || !file.open(QIODevice::WriteOnly) || file.write(content) != content.size() ||
            !file.commit()) {
            return std::nullopt;
        }
    }
    return folder.path();
}

QByteArray line(const QJsonObject& message) {
    return QJsonDocument{message}.toJson(QJsonDocument::Compact) + '\n';
}

} // namespace

QJsonObject engineTexts() {
    QJsonObject out;
    const auto add = [&out](std::string_view english, std::string_view polish) {
        out.insert(QString::fromUtf8(english), QString::fromUtf8(polish));
    };
    for (const auto& [english, polish] : core::text::messageTranslations()) {
        add(english, polish);
    }
    for (const char* text : {"Yes", "No", "Save As", "Drawings (*.pongo *.mcad *.dxf *.dwg)"}) { // windows have them too
        add(text, core::text::polish(text).value_or(text));
    }
    return out;
}

bool startEngine(QProcess& process, const QString& python, const QJsonObject& job) {
    const auto folder = engineFolder();
    if (!folder) {
        return false;
    }
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.remove(QStringLiteral("PYTHONHOME")); // of another Python, when set
    process.setProcessEnvironment(environment);
    // -P: neither the folder of the engine nor the current one hides a module.
    process.start(
        python, {QStringLiteral("-P"), QStringLiteral("-X"), QStringLiteral("utf8"), *folder + QStringLiteral("/run_script.py")}
    );
    auto message = job;
    message.insert(QStringLiteral("protocol"), kProtocol);
    if (core::text::language() != core::text::Language::English) {
        message.insert(QStringLiteral("texts"), engineTexts());
    }
    process.write(line(message));
    return true;
}

QString failureText(const QJsonObject& failed) {
    const QString message = failed.value(QStringLiteral("message")).toString();
    const auto at = failed.value(QStringLiteral("line"));
    if (!at.isDouble()) {
        return said("Script error: %1").arg(message);
    }
    QString out = said("Script error in line %1: %2").arg(at.toInt()).arg(message);
    if (const QString code = failed.value(QStringLiteral("code")).toString(); !code.isEmpty()) {
        out += QStringLiteral("\n    ") + code;
    }
    return out;
}

ScriptRun::ScriptRun(const core::model::Document& drawing, std::string description, QObject* parent)
    : QObject{parent}
    , document_{drawing, std::move(description)} {
    connect(&process_, &QProcess::readyReadStandardOutput, this, &ScriptRun::read);
    connect(&process_, &QProcess::readyReadStandardError, this, [this] {
        constexpr qsizetype kKept = 4000;
        errors_ = (errors_ + process_.readAllStandardError()).right(kKept);
    });
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && !std::exchange(ended_, true)) {
            emit failed(said("Python could not be started: %1").arg(process_.errorString()));
        }
    });
    connect(&process_, &QProcess::finished, this, [this] {
        read();
        if (!std::exchange(ended_, true)) {
            const auto output = QString::fromUtf8(errors_).trimmed();
            emit failed(said("The script ended unexpectedly.") + (output.isEmpty() ? QString{} : QLatin1Char('\n') + output));
        }
    });
}

ScriptRun::~ScriptRun() {
    stop();
}

void ScriptRun::setFiles(ScriptFiles files, Place place) {
    files_ = std::move(files);
    place_ = std::move(place);
}

void ScriptRun::start(
    const QString& python, const ScriptSource& source, const QString& command, std::span<const core::model::EntityId> selection
) {
    QJsonArray ids;
    for (const auto id : selection) {
        ids.append(static_cast<qint64>(id.value));
    }
    const QJsonObject job{
        {QStringLiteral("job"), QStringLiteral("run")},
        {QStringLiteral("path"), QDir::toNativeSeparators(source.path)},
        {QStringLiteral("source"), QString::fromLatin1(source.text)}, // the bytes, one letter each
        {QStringLiteral("command"), command},
        {QStringLiteral("selection"), ids},
        {QStringLiteral("drawing"), QJsonObject{
            {QStringLiteral("name"), place_.name}, {QStringLiteral("path"), QDir::toNativeSeparators(place_.path)}
        }},
    };
    if (!startEngine(process_, python, job) && !std::exchange(ended_, true)) {
        emit failed(said("The pongocad library for Python could not be prepared."));
    }
}

void ScriptRun::answer(const QJsonValue& value) {
    send({{QStringLiteral("result"), value}});
}

void ScriptRun::stop() {
    ended_ = true;
    if (process_.state() != QProcess::NotRunning) {
        process_.disconnect(this);
        process_.kill();
        process_.waitForFinished(1000);
    }
}

void ScriptRun::send(const QJsonObject& message) {
    if (!ended_) {
        process_.write(line(message));
    }
}

void ScriptRun::read() {
    while (!ended_ && process_.canReadLine()) {
        handle(QJsonDocument::fromJson(process_.readLine()).object());
    }
}

void ScriptRun::handle(const QJsonObject& message) {
    if (message.contains(QStringLiteral("done"))) {
        ended_ = true;
        emit finished();
        return;
    }
    if (const auto failure = message.value(QStringLiteral("failed")); failure.isObject()) {
        ended_ = true;
        emit failed(failureText(failure.toObject()), failure.toObject().value(QStringLiteral("line")).toInt());
        return;
    }
    const QString method = message.value(QStringLiteral("call")).toString();
    const auto params = message.value(QStringLiteral("params")).toObject();
    if (method == QStringLiteral("ask")) {
        emit asked(params);
        return;
    }
    if (method == QStringLiteral("print")) {
        // Answered like the rest: a script that prints without end waits for us.
        emit printed(params.value(QStringLiteral("text")).toString());
        send({{QStringLiteral("result"), QJsonValue{}}});
        return;
    }
    const auto result = call(method, params);
    send(result ? QJsonObject{{QStringLiteral("result"), *result}} : QJsonObject{{QStringLiteral("error"), result.error()}});
}

ScriptDocument::Answer ScriptRun::call(const QString& method, const QJsonObject& params) {
    if (method == QStringLiteral("open_drawing")) {
        return openDrawing(params.value(QStringLiteral("path")).toString());
    }
    if (method == QStringLiteral("new_drawing")) {
        others_.push_back({std::make_unique<ScriptDocument>(core::model::Document{}, std::string{})});
        return QJsonValue{};
    }
    if (method == QStringLiteral("close_drawing")) {
        if (!others_.empty()) {
            others_.pop_back();
        }
        return QJsonValue{};
    }
    if (method == QStringLiteral("save_drawing")) {
        return saveDrawing(params.value(QStringLiteral("path")).toString());
    }
    if (method == QStringLiteral("export_pdf")) {
        return exportPdf(params);
    }
    if (place_.blockEditor && others_.empty() && method.endsWith(QStringLiteral("_layout"))) {
        return std::unexpected{said("A block has no layouts: close the block editor first")};
    }
    return (others_.empty() ? document_ : *others_.back().document).call(method, params);
}

ScriptDocument::Answer ScriptRun::openDrawing(const QString& path) {
    if (!files_.open) {
        return std::unexpected{said("Files cannot be opened here")};
    }
    auto opened = files_.open(path);
    if (!opened) {
        return std::unexpected{QStringLiteral("%1: %2").arg(QFileInfo{path}.fileName(), opened.error())};
    }
    const int skipped = opened->skipped;
    others_.push_back({std::make_unique<ScriptDocument>(std::move(opened->document), std::string{}), path, skipped});
    return skipped;
}

ScriptDocument::Answer ScriptRun::saveDrawing(const QString& path) {
    if (!files_.save) {
        return std::unexpected{said("Files cannot be saved here")};
    }
    if (!others_.empty() && others_.back().skipped > 0 && QFileInfo{path} == QFileInfo{others_.back().path}) {
        return std::unexpected{said("%1: saving would remove from the file objects that PongoCAD did not read. Give another name.")
                                   .arg(QFileInfo{path}.fileName())};
    }
    auto& target = others_.empty() ? document_ : *others_.back().document;
    if (const auto saved = files_.save(target.upToDate(), path); !saved) {
        return std::unexpected{QStringLiteral("%1: %2").arg(QFileInfo{path}.fileName(), saved.error())};
    }
    written_.append(path);
    return QJsonValue{};
}

ScriptDocument::Answer ScriptRun::exportPdf(const QJsonObject& params) {
    if (!files_.pdf) {
        return std::unexpected{said("Files cannot be saved here")};
    }
    auto& target = others_.empty() ? document_ : *others_.back().document;
    const QString path = params.value(QStringLiteral("path")).toString();
    const QString drawing = others_.empty() ? place_.name : QFileInfo{others_.back().path}.completeBaseName();
    const auto pages = target.pages(params, drawing);
    if (!pages) {
        return std::unexpected{pages.error()};
    }
    if (const auto saved = files_.pdf(target.upToDate(), path, *pages); !saved) {
        return std::unexpected{saved.error()};
    }
    written_.append(path);
    return QJsonValue{};
}

} // namespace pongocad::automation
