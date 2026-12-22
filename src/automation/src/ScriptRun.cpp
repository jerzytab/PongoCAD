#include <microcad/automation/ScriptRun.hpp>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>

#include <utility>

namespace microcad::automation {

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
         {QStringLiteral("run_script.py"), QStringLiteral("microcad/__init__.py"), QStringLiteral("microcad/_engine.py")}) {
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
    process.write(line(message));
    return true;
}

QString failureText(const QJsonObject& failed) {
    const QString message = failed.value(QStringLiteral("message")).toString();
    const auto at = failed.value(QStringLiteral("line"));
    if (!at.isDouble()) {
        return QStringLiteral("Błąd skryptu: %1").arg(message);
    }
    QString out = QStringLiteral("Błąd skryptu w wierszu %1: %2").arg(at.toInt()).arg(message);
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
            emit failed(QStringLiteral("Nie udało się uruchomić Pythona: %1").arg(process_.errorString()));
        }
    });
    connect(&process_, &QProcess::finished, this, [this] {
        read();
        if (!std::exchange(ended_, true)) {
            const auto said = QString::fromUtf8(errors_).trimmed();
            emit failed(QStringLiteral("Skrypt zakończył się nieoczekiwanie.") + (said.isEmpty() ? QString{} : QLatin1Char('\n') + said));
        }
    });
}

ScriptRun::~ScriptRun() {
    stop();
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
    };
    if (!startEngine(process_, python, job) && !std::exchange(ended_, true)) {
        emit failed(QStringLiteral("Nie udało się przygotować biblioteki microcad dla Pythona."));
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
        emit failed(failureText(failure.toObject()));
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
    const auto result = document_.call(method, params);
    send(result ? QJsonObject{{QStringLiteral("result"), *result}} : QJsonObject{{QStringLiteral("error"), result.error()}});
}

} // namespace microcad::automation
