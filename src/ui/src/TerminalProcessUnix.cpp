// A shell in a pseudoterminal.

#include "TerminalProcess.hpp"

#include "Translated.hpp"

#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSocketNotifier>

#include <array>
#include <cerrno>
#include <cstdlib>
#include <string>
#include <utility>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace pongocad::ui {

namespace {

winsize sizeOf(int columns, int rows) {
    winsize size{};
    size.ws_col = static_cast<unsigned short>(columns);
    size.ws_row = static_cast<unsigned short>(rows);
    return size;
}

QString shellProgram() {
    const auto own = qEnvironmentVariable("SHELL");
    return QFileInfo{own}.isExecutable() ? own : QStringLiteral("/bin/sh");
}

} // namespace

struct TerminalProcess::System {
    int terminal{-1};
    std::unique_ptr<QSocketNotifier> readable{};
    std::unique_ptr<QSocketNotifier> writable{};
    QByteArray waiting{}; ///< to be written
    QProcess process{};

    void close() {
        readable.reset();
        writable.reset();
        if (terminal >= 0) {
            ::close(std::exchange(terminal, -1)); // the shell is told that the terminal has gone
        }
    }
};

TerminalProcess::TerminalProcess(QObject* parent) : QObject{parent}, system_{std::make_unique<System>()} {}

TerminalProcess::~TerminalProcess() {
    system_->process.disconnect(this);
    system_->close();
    constexpr int kPatience = 500;
    if (system_->process.state() != QProcess::NotRunning && !system_->process.waitForFinished(kPatience)) {
        system_->process.kill();
        system_->process.waitForFinished(kPatience);
    }
}

std::expected<void, QString> TerminalProcess::start(const QString& folder, int columns, int rows) {
    const auto failed = [](const QString& why) { return std::unexpected{tl("The terminal could not be started: %1").arg(why)}; };
    auto& system = *system_;
    system.terminal = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC | O_NONBLOCK);
    std::array<char, 128> name{};
    if (system.terminal < 0 || grantpt(system.terminal) != 0 || unlockpt(system.terminal) != 0 || ptsname_r(system.terminal, name.data(), name.size()) != 0) {
        return failed(qt_error_string(errno));
    }
    resize(columns, rows);
    system.process.setChildProcessModifier([other = std::string{name.data()}] { // only what is allowed between fork and exec
        setsid();
        const int end = open(other.c_str(), O_RDWR);
        if (end < 0) {
            _exit(127);
        }
        ioctl(end, TIOCSCTTY, 0);
        dup2(end, STDIN_FILENO);
        dup2(end, STDOUT_FILENO);
        dup2(end, STDERR_FILENO);
        if (end > STDERR_FILENO) {
            ::close(end);
        }
    });
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("TERM"), QStringLiteral("xterm-256color"));
    environment.remove(QStringLiteral("COLUMNS")); // of the terminal from which this program was started
    environment.remove(QStringLiteral("LINES"));
    system.process.setProcessEnvironment(environment);
    system.process.setWorkingDirectory(folder);

    const auto read = [this] {
        std::array<char, 16384> buffer{};
        const auto count = ::read(system_->terminal, buffer.data(), buffer.size());
        if (count > 0) {
            emit came(QByteArray{buffer.data(), static_cast<qsizetype>(count)});
        } else if (count == 0 || (errno != EAGAIN && errno != EINTR)) {
            system_->readable->setEnabled(false); // nobody is at the other end
        }
        return count > 0;
    };
    system.readable = std::make_unique<QSocketNotifier>(system.terminal, QSocketNotifier::Read);
    system.writable = std::make_unique<QSocketNotifier>(system.terminal, QSocketNotifier::Write);
    system.writable->setEnabled(false);
    connect(system.readable.get(), &QSocketNotifier::activated, this, read);
    connect(system.writable.get(), &QSocketNotifier::activated, this, [this] { write({}); });
    connect(&system.process, &QProcess::finished, this, [this, read] {
        constexpr int kMostChunks = 64;
        for (int i = 0; i < kMostChunks && system_->readable && read(); ++i) {
        }
        system_->close();
        emit ended();
    });
    system.process.start(shellProgram(), {QStringLiteral("-i")});
    if (!system.process.waitForStarted()) {
        return failed(system.process.errorString());
    }
    return {};
}

void TerminalProcess::write(const QByteArray& bytes) {
    auto& system = *system_;
    if (system.terminal < 0) {
        return;
    }
    system.waiting += bytes;
    const auto count = ::write(system.terminal, system.waiting.constData(), static_cast<std::size_t>(system.waiting.size()));
    if (count > 0) {
        system.waiting.remove(0, static_cast<qsizetype>(count));
    } else if (count < 0 && errno != EAGAIN && errno != EINTR) {
        system.waiting.clear();
    }
    if (system.writable) {
        system.writable->setEnabled(!system.waiting.isEmpty());
    }
}

void TerminalProcess::resize(int columns, int rows) {
    if (system_->terminal >= 0) {
        const auto size = sizeOf(columns, rows);
        ioctl(system_->terminal, TIOCSWINSZ, &size);
    }
}

} // namespace pongocad::ui
