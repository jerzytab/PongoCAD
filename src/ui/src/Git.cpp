#include "Git.hpp"

#include "Translated.hpp"

#include <QElapsedTimer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>

namespace pongocad::ui {

QString gitProgram() {
    const QString name = QStringLiteral("git");
    QString found = QStandardPaths::findExecutable(name);
#ifdef _WIN32
    if (found.isEmpty()) { // its installer may leave PATH alone
        const auto folder = [](const char* variable, const char* rest) { return qEnvironmentVariable(variable) + QLatin1String{rest}; };
        found = QStandardPaths::findExecutable(name, {folder("ProgramFiles", "/Git/cmd"), folder("LOCALAPPDATA", "/Programs/Git/cmd")});
    }
#endif
    return found;
}

std::expected<QByteArray, QString> askGit(const GitCall& call) {
    if (call.folder.isEmpty()) { // git would take the folder PongoCAD was started in
        return std::unexpected{tl("The folder of the repository is not known.")};
    }
    QProcess git;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    environment.insert(QStringLiteral("GIT_NO_LAZY_FETCH"), QStringLiteral("1"));
    // Without "ext" and the like, which run whatever the address says.
    environment.insert(QStringLiteral("GIT_ALLOW_PROTOCOL"), call.network ? QStringLiteral("https:http:ssh:git:file") : QStringLiteral("no-protocol"));
    if (call.network || call.inEnglish) {
        environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8")); // the answer is looked into
    }
    if (!call.index.isEmpty()) {
        environment.insert(QStringLiteral("GIT_INDEX_FILE"), call.index);
    }
    git.setProcessEnvironment(environment);
    git.setWorkingDirectory(call.folder);
    const QStringList safely{
        QStringLiteral("--no-pager"), QStringLiteral("--no-optional-locks"), QStringLiteral("--literal-pathspecs"),
        QStringLiteral("-c"), QStringLiteral("core.fsmonitor=false")
    };
    git.start(gitProgram(), safely + call.arguments);
    git.write(call.input);
    git.closeWriteChannel();
    QElapsedTimer timer;
    timer.start();
    constexpr int kStep = 100;
    while (!git.waitForFinished(kStep)) {
        if (git.error() == QProcess::FailedToStart) {
            return std::unexpected{tl("Git could not be started: %1").arg(git.errorString())};
        }
        if (git.state() == QProcess::NotRunning) {
            break;
        }
        const bool unwanted = call.stop != nullptr && *call.stop;
        if (unwanted || timer.elapsed() > call.longest) {
            git.kill();
            git.waitForFinished();
            return std::unexpected{unwanted ? QString{} : tl("Git has not answered for too long.")};
        }
    }
    if (git.exitStatus() != QProcess::NormalExit || (git.exitCode() != 0 && git.exitCode() != call.alsoFine)) {
        const auto errors = git.readAllStandardError().trimmed();
        auto text = QString::fromUtf8(errors.isEmpty() ? git.readAllStandardOutput().trimmed() : errors);
        static const QRegularExpression kSecret{QStringLiteral(R"(://[^/@\s]+@)")};
        return std::unexpected{tl("Git has reported: %1").arg(text.replace(kSecret, QStringLiteral("://")))};
    }
    return git.readAllStandardOutput();
}

} // namespace pongocad::ui
