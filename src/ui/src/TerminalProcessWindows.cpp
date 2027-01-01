// A shell in a pseudoconsole (ConPTY, Windows 10 1809 and later).

#include "TerminalProcess.hpp"

#include "Translated.hpp"

#include <QDir>
#include <QFileInfo>
#include <QSemaphore>
#include <QThread>
#include <QWinEventNotifier>

#include <array>
#include <atomic>
#include <cstddef>
#include <utility>
#include <vector>

#undef _WIN32_WINNT
#undef NTDDI_VERSION
#define _WIN32_WINNT 0x0A00
#define NTDDI_VERSION 0x0A000006
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace pongocad::ui {

namespace {

class Handle {
public:
    Handle() = default;
    explicit Handle(HANDLE handle) : handle_{handle} {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { close(); }
    void close() {
        if (handle_ != nullptr) {
            CloseHandle(std::exchange(handle_, nullptr));
        }
    }
    [[nodiscard]] HANDLE get() const noexcept { return handle_; }
    [[nodiscard]] HANDLE* out() noexcept { return &handle_; }

private:
    HANDLE handle_{nullptr};
};

/// By the whole path: a program of the same name may lie in the folder of a script.
QString shellProgram() {
    std::array<wchar_t, MAX_PATH> buffer{};
    const auto length = GetSystemDirectoryW(buffer.data(), static_cast<UINT>(buffer.size()));
    const auto system = QString::fromWCharArray(buffer.data(), static_cast<qsizetype>(length));
    const auto powerShell = system + QStringLiteral("\\WindowsPowerShell\\v1.0\\powershell.exe");
    return QFileInfo::exists(powerShell) ? QStringLiteral("\"%1\" -NoLogo").arg(powerShell) : QStringLiteral("\"%1\\cmd.exe\"").arg(system);
}

COORD sizeOf(int columns, int rows) { return {static_cast<SHORT>(columns), static_cast<SHORT>(rows)}; }

} // namespace

struct TerminalProcess::System {
    static constexpr int kChunks = 8; ///< read ahead of what is shown, so that a flood does not fill the memory
    HPCON console{nullptr};
    Handle toShell{};
    Handle fromShell{};
    Handle process{};
    std::unique_ptr<QThread> reader{};
    std::unique_ptr<QWinEventNotifier> end{};
    QSemaphore room{kChunks};
    std::atomic<bool> closing{false};

    /// The reader goes on meanwhile: older Windows waits here until all is read.
    void closeConsole() {
        constexpr int kEnough = 1 << 20;
        room.release(kEnough);
        if (console != nullptr) {
            ClosePseudoConsole(std::exchange(console, nullptr));
        }
    }
};

TerminalProcess::TerminalProcess(QObject* parent) : QObject{parent}, system_{std::make_unique<System>()} {}

TerminalProcess::~TerminalProcess() {
    system_->closing = true;
    system_->end.reset();
    system_->closeConsole();
    if (system_->reader) {
        system_->reader->wait();
    }
}

std::expected<void, QString> TerminalProcess::start(const QString& folder, int columns, int rows) {
    const auto failed = [] { return std::unexpected{tl("The terminal could not be started: %1").arg(qt_error_string(static_cast<int>(GetLastError())))}; };
    Handle consoleReads;
    Handle consoleWrites;
    if (CreatePipe(consoleReads.out(), system_->toShell.out(), nullptr, 0) == 0 || CreatePipe(system_->fromShell.out(), consoleWrites.out(), nullptr, 0) == 0
        || FAILED(CreatePseudoConsole(sizeOf(columns, rows), consoleReads.get(), consoleWrites.get(), 0, &system_->console))) {
        return failed();
    }
    consoleReads.close(); // else the end of the other side would never be seen
    consoleWrites.close();

    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<std::byte> room(size);
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES; // empty ones: those of this program would be taken in place of the console
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(room.data());
    if (InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size) == 0
        || UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, system_->console, sizeof(system_->console), nullptr, nullptr) == 0) {
        return failed();
    }
    auto command = shellProgram().toStdWString();
    const auto where = QDir::toNativeSeparators(folder).toStdWString();
    PROCESS_INFORMATION made{};
    const bool started = CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT,
                                        nullptr, where.c_str(), &startup.StartupInfo, &made) != 0;
    const auto trouble = GetLastError();
    DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (!started) {
        SetLastError(trouble);
        return failed();
    }
    CloseHandle(made.hThread);
    *system_->process.out() = made.hProcess;

    system_->reader.reset(QThread::create([this, system = system_.get()] {
        std::array<char, 16384> buffer{};
        DWORD count = 0;
        while (ReadFile(system->fromShell.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr) != 0 && count > 0) {
            if (system->closing) {
                continue; // only to let the console close
            }
            system->room.acquire();
            QMetaObject::invokeMethod(this, [this, bytes = QByteArray{buffer.data(), static_cast<qsizetype>(count)}] {
                emit came(bytes);
                system_->room.release();
            }, Qt::QueuedConnection);
        }
    }));
    connect(system_->reader.get(), &QThread::finished, this, [this] { emit ended(); });
    system_->reader->start();
    system_->end = std::make_unique<QWinEventNotifier>(system_->process.get());
    connect(system_->end.get(), &QWinEventNotifier::activated, this, [this] {
        system_->end->setEnabled(false);
        system_->closeConsole(); // then the reader ends, after the last words
    });
    return {};
}

void TerminalProcess::write(const QByteArray& bytes) {
    DWORD written = 0;
    for (qsizetype from = 0; from < bytes.size(); from += written) {
        if (WriteFile(system_->toShell.get(), bytes.constData() + from, static_cast<DWORD>(bytes.size() - from), &written, nullptr) == 0) {
            return; // it has ended
        }
    }
}

void TerminalProcess::resize(int columns, int rows) {
    if (system_->console != nullptr) {
        ResizePseudoConsole(system_->console, sizeOf(columns, rows));
    }
}

} // namespace pongocad::ui
